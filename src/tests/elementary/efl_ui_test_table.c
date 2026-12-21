#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#include <Efl_Ui.h>
#include <Elementary.h>
#include "elm_suite.h"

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
   Efl_Gfx_Hint_Aspect      mode;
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
     EINA_RECT((200 - 70) * 0.8, (200 - 70) * 0.2, 70, 70), "[3]" },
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
     EINA_RECT((200 - 70) * 0.8, 0, 70, 70 * 3), "[6]" },
   { EINA_SIZE2D(-1, -1), EINA_SIZE2D(70, 70), 0, 1, 0.3, 0.7, 0, 0, 0, 0,
     EFL_GFX_HINT_ASPECT_BOTH, EINA_SIZE2D(1, 3), EINA_TRUE, EINA_FALSE,
     EINA_SIZE2D(300, 300), EINA_SIZE2D(300, 300),
     EINA_RECT((300 - 70) * 0.8, (300 - 70 * 3) * 0.7, 70, 70 * 3), "[7]" },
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
     EINA_RECT((200 - 70) * 0.8, 0, 70, 70 * 3), "[10]" },
   { EINA_SIZE2D(-1, 150), EINA_SIZE2D(70, 70), 0, 1, 0.3, 0.7, 0, 0, 0, 0,
     EFL_GFX_HINT_ASPECT_BOTH, EINA_SIZE2D(1, 3), EINA_TRUE, EINA_FALSE,
     EINA_SIZE2D(300, 300), EINA_SIZE2D(300, 300),
     EINA_RECT((300 - 70) * 0.8, (300 - 70 * 3) * 0.7, 70, 70 * 3), "[11]" },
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
        EINA_RECT((150 - 70) * 0.3, (300 - 210) * 0.2, 70, 70), "[0/0 weight btn]" },
      { EINA_SIZE2D(-1, -1), EINA_SIZE2D(70, 70), 1, 0, 0.8, 0.2, 0, 0, 0, 0,
        EFL_GFX_HINT_ASPECT_HORIZONTAL, EINA_SIZE2D(1, 2), EINA_TRUE, EINA_FALSE,
        EINA_SIZE2D(150, 300), EINA_SIZE2D(150, 300),
        EINA_RECT((150 - 70) * 0.8, (300 - 210) * 0.2 + 70, 70, 70 * 2), "[0/0 weight btn2]" }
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
};

static Hint hints_matrix[] = {
   { EINA_SIZE2D(-1, -1), EINA_SIZE2D(50, 50), 0, 0, 0.2, 0.8, 0, 0, 0, 0,
     EFL_GFX_HINT_ASPECT_NONE, EINA_SIZE2D(0, 0), EINA_FALSE, EINA_TRUE,
     EINA_SIZE2D(300, 300), EINA_SIZE2D(300, 300),
     EINA_RECT(10 + (90 - 50) * 0.2, 20, 50, (300 - 50) / 3), "pack btn1" },
   { EINA_SIZE2D(-1, -1), EINA_SIZE2D(50, 50), 0, 0, 0.5, 0.5, 20, 20, 0, 0,
     EFL_GFX_HINT_ASPECT_NONE, EINA_SIZE2D(0, 0), EINA_TRUE, EINA_TRUE,
     EINA_SIZE2D(300, 300), EINA_SIZE2D(300, 300),
     EINA_RECT(10 + (90 - 50) * 0.5, 103 + 5, 50, (300 - 50) / 3), "pack btn2" },
   { EINA_SIZE2D(-1, -1), EINA_SIZE2D(50, 50), 0, 1, -99, 100, 0, 0, 0, 0,
     EFL_GFX_HINT_ASPECT_NONE, EINA_SIZE2D(0, 0), EINA_FALSE, EINA_FALSE,
     EINA_SIZE2D(300, 300), EINA_SIZE2D(300, 300),
     EINA_RECT(10, 191 + 5 + (83 - 50) * 1, 50, 50), "pack btn3" },
   { EINA_SIZE2D(-1, -1), EINA_SIZE2D(50, 50), 0, 0, 0.5, 0.5, 0, 0, 0, 0,
     EFL_GFX_HINT_ASPECT_NONE, EINA_SIZE2D(0, 0), EINA_TRUE, EINA_TRUE,
     EINA_SIZE2D(300, 300), EINA_SIZE2D(300, 300),
     EINA_RECT(110, 20, 170 * 2 / 3, (300 - 50) / 3), "pack btn4" },
   { EINA_SIZE2D(-1, -1), EINA_SIZE2D(50, 70), 2, 2, 0.5, 0.5, 0, 0, 0, 0,
     EFL_GFX_HINT_ASPECT_NONE, EINA_SIZE2D(0, 0), EINA_TRUE, EINA_TRUE,
     EINA_SIZE2D(300, 300), EINA_SIZE2D(300, 300),
     EINA_RECT(110, 103 + 5, 170 * 2 / 3, (300 - 50) / 3), "pack btn5" },
   { EINA_SIZE2D(-1, -1), EINA_SIZE2D(50, 50), 1, 1, 0.5, 0.5, 0, 0, 0, 0,
     EFL_GFX_HINT_ASPECT_NONE, EINA_SIZE2D(0, 0), EINA_TRUE, EINA_TRUE,
     EINA_SIZE2D(300, 300), EINA_SIZE2D(300, 300),
     EINA_RECT(110, 191 + 5, 170 * 2 / 3, (300 - 50) / 3), "pack btn6" },
   { EINA_SIZE2D(-1, -1), EINA_SIZE2D(50, 50), 1, 0, 0.5, 0.5, 0, 0, 0, 0,
     EFL_GFX_HINT_ASPECT_NONE, EINA_SIZE2D(0, 0), EINA_TRUE, EINA_TRUE,
     EINA_SIZE2D(300, 300), EINA_SIZE2D(300, 300),
     EINA_RECT(120 + 170 * 2 / 3, 20, 170 / 3, (300 - 50) / 3), "pack btn7" },
   { EINA_SIZE2D(-1, -1), EINA_SIZE2D(50, 50), 1, 1, 0.5, 0.5, 0, 0, 0, 0,
     EFL_GFX_HINT_ASPECT_NONE, EINA_SIZE2D(0, 0), EINA_TRUE, EINA_TRUE,
     EINA_SIZE2D(300, 300), EINA_SIZE2D(300, 300),
     EINA_RECT(120 + 170 * 2 / 3, 103 + 5, 170 / 3, (300 - 50) * 2 / 3 + 5), "pack btn8" },
   { EINA_SIZE2D(-1, -1), EINA_SIZE2D(50, 50), 1, 1, 0.5, 0.5, 0, 0, 0, 0,
     EFL_GFX_HINT_ASPECT_NONE, EINA_SIZE2D(0, 0), EINA_TRUE, EINA_TRUE,
     EINA_SIZE2D(300, 300), EINA_SIZE2D(300, 300),
     EINA_RECT(120 + 170 * 2 / 3, 191 + 5, 170 / 3, (300 - 50) / 3), "pack btn9" },
};

static Eo *win, *layout;

static void
btn_hint_set(Eo *btn, Hint *hint)
{
   efl_gfx_entity_size_set(layout, hint->layout_size);
   efl_gfx_hint_size_min_set(layout, hint->layout_size);
   efl_gfx_hint_size_max_set(btn, hint->max);
   efl_gfx_hint_size_min_set(btn, hint->min);
   efl_gfx_hint_margin_set(btn, hint->marginl, hint->marginr,
                                     hint->margint, hint->marginb);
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

   layout = efl_add(EFL_UI_TABLE_CLASS, win);
}

EFL_START_TEST (efl_ui_table_class_check)
{
   const char *class;

   class = efl_class_name_get(layout);

   ck_assert(class != NULL);
   ck_assert(!strcmp(class, "Efl.Ui.Table"));
}
EFL_END_TEST

EFL_START_TEST (efl_ui_table_layout_update)
{
   int i, max_index = (sizeof(hints) / sizeof(Hint));

   efl_gfx_arrangement_content_align_set(layout, 0.8, 0.2);
   efl_ui_layout_orientation_set(layout, EFL_UI_LAYOUT_ORIENTATION_VERTICAL);

   Eo *btn = efl_add(EFL_UI_BUTTON_CLASS, layout,
                     efl_pack_table(layout, efl_added, 0, 0, 1, 1));

   for (i = 0; i < max_index; i++)
     {
        btn_hint_set(btn, &hints[i]);
        btn_geom_assert(&hints[i], efl_gfx_entity_geometry_get(btn));
     }
}
EFL_END_TEST

EFL_START_TEST (efl_ui_table_layout_update_pack)
{
   int i, max_index2, max_index3;
   Eo *btn, *btn2, *btn3;

   efl_gfx_arrangement_content_align_set(layout, 0.8, 0.2);
   efl_ui_layout_orientation_set(layout, EFL_UI_LAYOUT_ORIENTATION_VERTICAL);

   max_index2 = ((sizeof(hints2) / sizeof(Hint)) / 2);
   max_index3 = ((sizeof(hints3) / sizeof(Hint)) / 3);

   btn = efl_add(EFL_UI_BUTTON_CLASS, layout,
                 efl_pack_table(layout, efl_added, 0, 0, 1, 1));
   btn2 = efl_add(EFL_UI_BUTTON_CLASS, layout,
                  efl_pack_table(layout, efl_added, 0, 1, 1, 1));

   for (i = 0; i < max_index2; i++)
     {
        btn_hint_set(btn, &hints2[i][0]);
        btn_hint_set(btn2, &hints2[i][1]);
        btn_geom_assert(&hints2[i][0], efl_gfx_entity_geometry_get(btn));
        btn_geom_assert(&hints2[i][1], efl_gfx_entity_geometry_get(btn2));
     }

   btn3 = efl_add(EFL_UI_BUTTON_CLASS, layout,
                  efl_pack_table(layout, efl_added, 0, 2, 1, 1));

   for (i = 0; i < max_index3; i++)
     {
        btn_hint_set(btn, &hints3[i][0]);
        btn_hint_set(btn2, &hints3[i][1]);
        btn_hint_set(btn3, &hints3[i][2]);
        btn_geom_assert(&hints3[i][0], efl_gfx_entity_geometry_get(btn));
        btn_geom_assert(&hints3[i][1], efl_gfx_entity_geometry_get(btn2));
        btn_geom_assert(&hints3[i][2], efl_gfx_entity_geometry_get(btn3));
     }
}
EFL_END_TEST

EFL_START_TEST (efl_ui_table_layout_update_matrix)
{
   int i, j, max_index = (sizeof(hints_matrix) / sizeof(Hint));
   Eo *btn[9];

   efl_gfx_arrangement_content_align_set(layout, 0.8, 0.2);
   efl_ui_layout_orientation_set(layout, EFL_UI_LAYOUT_ORIENTATION_VERTICAL);

   efl_gfx_hint_margin_set(layout, 10, 10, 20, 20);
   efl_ui_table_homogeneous_set(layout, 0, 1);
   efl_gfx_arrangement_content_padding_set(layout, 10, 5);

   for (i = 0; i < 3; i++)
     {
        for (j = 0; j < 3; j++)
        {
           btn[3 * i + j] = efl_add(EFL_UI_BUTTON_CLASS, layout);

           if ((i == 2) && (j == 1))
             efl_pack_table(layout, btn[3 * i + j], i, j, 1, 2);
           else
             efl_pack_table(layout, btn[3 * i + j], i, j, 1, 1);
        }
     }
   for (i = 0; i < max_index; i++)
     btn_hint_set(btn[i], &hints_matrix[i]);

   for (i = 0; i < max_index; i++)
     btn_geom_assert(&hints_matrix[i], efl_gfx_entity_geometry_get(btn[i]));
}
EFL_END_TEST

EFL_START_TEST (efl_ui_table_size)
{
#define USERMIN_CHECK(a, b) \
   efl_canvas_group_calculate(layout); \
   user_min = efl_gfx_hint_size_min_get(layout); \
   ck_assert_msg(COORD_EQ(user_min.w, (a)) && COORD_EQ(user_min.h, (b)), \
                 "Case table_size failed... user_min: (%d, %d) expected user_min: (%d, %d)", \
                 user_min.w, user_min.h, (a), (b));

#define MIN_CHECK(a, b) \
   efl_canvas_group_calculate(layout); \
   min = efl_gfx_hint_size_combined_min_get(layout); \
   ck_assert_msg(COORD_EQ(min.w, (a)) && COORD_EQ(min.h, (b)), \
                 "Case table_size failed... min: (%d, %d) expected min: (%d, %d)", \
                 min.w, min.h, (a), (b));

   Eo *btn, *btn2, *btn3;
   Eina_Size2D min, user_min;

   btn = efl_add(EFL_UI_BUTTON_CLASS, layout,
                 efl_gfx_hint_size_min_set(efl_added, EINA_SIZE2D(100, 100)),
                 efl_pack_table(layout, efl_added, 0, 0, 1, 1));

   USERMIN_CHECK(0, 0);
   MIN_CHECK(100, 100);

   btn2 = efl_add(EFL_UI_BUTTON_CLASS, layout,
                  efl_gfx_hint_size_min_set(efl_added, EINA_SIZE2D(100, 100)),
                  efl_pack_table(layout, efl_added, 0, 1, 1, 1));
   btn3 = efl_add(EFL_UI_BUTTON_CLASS, layout,
                  efl_gfx_hint_size_min_set(efl_added, EINA_SIZE2D(100, 100)),
                  efl_pack_table(layout, efl_added, 0, 2, 1, 1));
   USERMIN_CHECK(0, 0);
   MIN_CHECK(100, 300);

   efl_pack_unpack(layout, btn);
   USERMIN_CHECK(0, 0);
   MIN_CHECK(100, 200);

   efl_pack_unpack(layout, btn2);
   USERMIN_CHECK(0, 0);
   MIN_CHECK(100, 100);

   efl_pack_unpack(layout, btn3);
   USERMIN_CHECK(0, 0);
   MIN_CHECK(0, 0);

   efl_pack_table(layout, btn, 0, 0, 1, 1);
   efl_gfx_hint_size_min_set(layout, EINA_SIZE2D(200, 200));
   USERMIN_CHECK(200, 200);
   MIN_CHECK(200, 200);

   efl_pack_table(layout, btn2, 0, 1, 1, 1);
   efl_pack_table(layout, btn3, 0, 2, 1, 1);
   USERMIN_CHECK(200, 200);
   MIN_CHECK(200, 300);

#undef USERMIN_ASSERT
#undef MIN_ASSERT
}
EFL_END_TEST

EFL_START_TEST (efl_ui_table_pack_table)
{
#define BTN_NUM 3
   Eo *o, *btn[BTN_NUM];
   Eina_Iterator *itr;
   int i, cols, rows;

   for (i = 0; i < BTN_NUM; i++)
     btn[i] = efl_add(EFL_UI_BUTTON_CLASS, layout);

   //pack test
   ck_assert(efl_pack(layout, btn[0]));
   ck_assert_ptr_eq(efl_pack_table_content_get(layout, 0, 0), btn[0]);
   efl_pack_table_size_get(layout, &cols, &rows);
   ck_assert_int_eq(cols, 1);
   ck_assert_int_eq(rows, 1);

   ck_assert(efl_pack_table(layout, btn[1], 6, 0, 1, 1));
   ck_assert_ptr_eq(efl_pack_table_content_get(layout, 6, 0), btn[1]);
   efl_pack_table_size_get(layout, &cols, &rows);
   ck_assert_int_eq(cols, 7);
   ck_assert_int_eq(rows, 1);

   ck_assert(efl_pack(layout, btn[2]));
   ck_assert_ptr_eq(efl_pack_table_content_get(layout, 7, 0), btn[2]);
   efl_pack_table_size_get(layout, &cols, &rows);
   ck_assert_int_eq(cols, 8);
   ck_assert_int_eq(rows, 1);

   ck_assert_int_eq(efl_content_count(layout), BTN_NUM);

   i = 0;
   itr = efl_content_iterate(layout);
   EINA_ITERATOR_FOREACH(itr, o)
     {
        ck_assert_ptr_eq(o, btn[i++]);
     }
   eina_iterator_free(itr);

   //unpack test
   ck_assert(efl_pack_unpack(layout, btn[2]));
   EXPECT_ERROR_START;
   ck_assert(!efl_pack_unpack(layout, btn[2]));
   EXPECT_ERROR_END;
   efl_pack_unpack_all(layout);
   ck_assert_int_eq(efl_content_count(layout), 0);
   ck_assert(!efl_invalidated_get(btn[0]));

   for (i = 0; i < BTN_NUM; i++)
     efl_pack(layout, btn[i]);

   efl_pack_clear(layout);
   ck_assert_int_eq(efl_content_count(layout), 0);
   ck_assert(efl_invalidated_get(btn[0]));
#undef BTN_NUM
}
EFL_END_TEST

/* Efl.Pack_Table.pack_table is a constructor of the table: each call puts
 * one more child at its cell. */
EFL_START_TEST (efl_ui_table_pack_table_at_construction)
{
   Eo *kids[3];
   Eo *a, *b, *c, *table;
   int col, row, cols, rows, colspan, rowspan;
   int i;

   for (i = 0; i < 3; i++)
     {
        kids[i] = efl_add(EFL_UI_BOX_CLASS, win);
        efl_gfx_hint_size_min_set(kids[i], EINA_SIZE2D(30, 20));
     }
   a = kids[0];
   b = kids[1];
   c = kids[2];

   table = efl_add(EFL_UI_TABLE_CLASS, win,
                   efl_pack_table(efl_added, a, 0, 0, 1, 1),
                   efl_pack_table(efl_added, b, 1, 0, 1, 1),
                   efl_pack_table(efl_added, c, 1, 2, 1, 1));
   ck_assert(table != NULL);

   efl_pack_table_size_get(table, &cols, &rows);
   ck_assert_int_eq(cols, 2);
   ck_assert_int_eq(rows, 3);
   ck_assert_int_eq(efl_content_count(table), 3);
   ck_assert_ptr_eq(efl_pack_table_content_get(table, 0, 0), a);
   ck_assert_ptr_eq(efl_pack_table_content_get(table, 1, 0), b);
   ck_assert_ptr_eq(efl_pack_table_content_get(table, 1, 2), c);
   ck_assert_ptr_eq(efl_pack_table_content_get(table, 0, 1), NULL);
   for (i = 0; i < 3; i++)
     ck_assert_ptr_eq(efl_ui_widget_parent_get(kids[i]), table);

   efl_pack_table_cell_column_get(table, c, &col, &colspan);
   efl_pack_table_cell_row_get(table, c, &row, &rowspan);
   ck_assert_int_eq(col, 1);
   ck_assert_int_eq(colspan, 1);
   ck_assert_int_eq(row, 2);
   ck_assert_int_eq(rowspan, 1);

   efl_gfx_entity_geometry_set(table, EINA_RECT(0, 0, 200, 300));
   efl_canvas_group_calculate(table);
   get_me_to_those_events(win);
   efl_canvas_group_calculate(table);
   {
      Eina_Rect ga = efl_gfx_entity_geometry_get(a);
      Eina_Rect gb = efl_gfx_entity_geometry_get(b);
      Eina_Rect gc = efl_gfx_entity_geometry_get(c);

      ck_assert_int_eq(ga.x, 0);
      ck_assert_int_eq(ga.y, 0);
      ck_assert_int_eq(gb.y, ga.y);
      ck_assert_int_gt(gb.x, ga.x);
      ck_assert_int_eq(gc.x, gb.x);
      ck_assert_int_gt(gc.y, gb.y);
      ck_assert_int_le(gc.x + gc.w, 200);
      ck_assert_int_le(gc.y + gc.h, 300);
   }

   efl_ref(a);
   efl_ref(c);
   efl_del(table);
   ck_assert(efl_invalidated_get(a));
   ck_assert(efl_invalidated_get(c));
   efl_unref(a);
   efl_unref(c);
}
EFL_END_TEST

EFL_START_TEST (efl_ui_table_properties)
{
   double h, v;
   unsigned int ph, pv;
   Eina_Bool homogeneoush, homogeneousv;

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
   ck_assert_int_eq(ph, 0);
   ck_assert_int_eq(pv, 0);

   efl_gfx_arrangement_content_padding_set(layout, 3, 8234);
   efl_gfx_arrangement_content_padding_get(layout, &ph, &pv);
   ck_assert_int_eq(ph, 3);
   ck_assert_int_eq(pv, 8234);

   //direction test
   ck_assert_int_eq(efl_ui_layout_orientation_get(layout), EFL_UI_LAYOUT_ORIENTATION_HORIZONTAL);

   efl_ui_layout_orientation_set(layout, EFL_UI_LAYOUT_ORIENTATION_VERTICAL);
   ck_assert_int_eq(efl_ui_layout_orientation_get(layout), EFL_UI_LAYOUT_ORIENTATION_VERTICAL);

   efl_ui_layout_orientation_set(layout, EFL_UI_LAYOUT_ORIENTATION_HORIZONTAL);
   ck_assert_int_eq(efl_ui_layout_orientation_get(layout), EFL_UI_LAYOUT_ORIENTATION_HORIZONTAL);

   efl_ui_layout_orientation_set(layout, EFL_UI_LAYOUT_ORIENTATION_DEFAULT);
   ck_assert_int_eq(efl_ui_layout_orientation_get(layout), EFL_UI_LAYOUT_ORIENTATION_HORIZONTAL);

   efl_ui_layout_orientation_set(layout, EFL_UI_LAYOUT_ORIENTATION_HORIZONTAL);
   ck_assert_int_eq(efl_ui_layout_orientation_get(layout), EFL_UI_LAYOUT_ORIENTATION_HORIZONTAL);

   //homogeneous test
   efl_ui_table_homogeneous_get(layout, &homogeneoush, &homogeneousv);
   ck_assert_int_eq(homogeneoush, 0);
   ck_assert_int_eq(homogeneousv, 0);

   efl_ui_table_homogeneous_set(layout, 123, -123);
   efl_ui_table_homogeneous_get(layout, &homogeneoush, &homogeneousv);
   ck_assert_int_eq(homogeneoush, 1);
   ck_assert_int_eq(homogeneousv, 1);

   efl_ui_table_homogeneous_set(layout, 1, 0);
   efl_ui_table_homogeneous_get(layout, &homogeneoush, &homogeneousv);
   ck_assert_int_eq(homogeneoush, 1);
   ck_assert_int_eq(homogeneousv, 0);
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
_table_child_taken(Taker_Kind kind)
{
   Eo *first = _mover(win), *moved = _mover(win), *last = _mover(win);
   Eo *taker;
   Eo *found;
   int removed = 0;

   taker = _taker_add(kind);

   ck_assert(efl_pack_table(layout, first, 0, 0, 1, 1));
   ck_assert(efl_pack_table(layout, moved, 1, 0, 1, 1));
   ck_assert(efl_pack_table(layout, last, 0, 1, 1, 1));
   efl_event_callback_add(layout, EFL_CONTAINER_EVENT_CONTENT_REMOVED, _removed_cb, &removed);
   _calculate(layout, 0, 0);

   _taken_by(kind, taker, moved);
   _calculate(taker, 300, 300);
   _calculate(layout, 0, 0);

   ck_assert_int_eq(efl_content_count(layout), 2);
   ck_assert_int_eq(_iterated(layout, moved), 0);
   ck_assert_int_eq(_iterated(layout, first), 1);
   ck_assert_int_eq(_iterated(layout, last), 1);
   found = efl_pack_table_content_get(layout, 1, 0);
   ck_assert_ptr_eq(found, NULL);
   ck_assert_int_eq(removed, 1);
   /* a plain widget parent places nothing: the old table must not either */
   if (kind == TAKEN_AS_SUB_OBJECT) efl_gfx_entity_position_set(moved, EINA_POSITION2D(300, 300));
   _calculate(layout, 0, 0);
   ck_assert_int_ge(efl_gfx_entity_position_get(moved).x, 300);
   ck_assert_int_ge(efl_gfx_entity_position_get(moved).y, 300);

   efl_del(layout);
   layout = NULL;
   ck_assert_int_eq(removed, 1);
   ck_assert(!efl_invalidated_get(moved));
   ck_assert(efl_invalidated_get(first));
   ck_assert(efl_invalidated_get(last));
   _calculate(taker, 300, 300);
   ck_assert_int_ge(efl_gfx_entity_position_get(moved).x, 300);

   efl_del(taker);
   ck_assert(efl_invalidated_get(moved));
}

EFL_START_TEST (efl_ui_table_child_taken_by_a_box)
{
   _table_child_taken(TAKEN_BY_BOX);
}
EFL_END_TEST

EFL_START_TEST (efl_ui_table_child_taken_as_content)
{
   _table_child_taken(TAKEN_AS_CONTENT);
}
EFL_END_TEST

EFL_START_TEST (efl_ui_table_child_taken_as_sub_object)
{
   _table_child_taken(TAKEN_AS_SUB_OBJECT);
}
EFL_END_TEST

EFL_START_TEST (efl_ui_table_child_deleted_after_being_taken)
{
   Eo *moved = _mover(win);
   Eo *other = efl_add(EFL_UI_BOX_CLASS, win);

   ck_assert(efl_pack_table(layout, moved, 0, 0, 1, 1));
   ck_assert(efl_pack_end(other, moved));
   efl_del(moved);
   _calculate(layout, 0, 0);
   _calculate(other, 100, 100);
   ck_assert_int_eq(efl_content_count(layout), 0);
   ck_assert_int_eq(efl_content_count(other), 0);
}
EFL_END_TEST

/* A table does not take what another table holds, and says so. */
EFL_START_TEST (efl_ui_table_child_of_another_table_is_refused)
{
   Eo *moved = _mover(win);
   Eo *other = efl_add(EFL_UI_TABLE_CLASS, win);

   ck_assert(efl_pack_table(layout, moved, 0, 0, 1, 1));
   EXPECT_ERROR_START;
   ck_assert(!efl_pack_table(other, moved, 0, 0, 1, 1));
   EXPECT_ERROR_END;
   ck_assert_int_eq(efl_content_count(layout), 1);
   ck_assert_int_eq(efl_content_count(other), 0);
}
EFL_END_TEST

EFL_START_TEST (efl_ui_table_child_deleted_but_referenced)
{
   Eo *kept = _mover(win), *dead = _mover(win);

   ck_assert(efl_pack_table(layout, kept, 0, 0, 1, 1));
   ck_assert(efl_pack_table(layout, dead, 1, 0, 1, 1));
   efl_ref(dead);
   efl_del(dead);
   ck_assert_int_eq(efl_content_count(layout), 1);
   ck_assert_int_eq(_iterated(layout, dead), 0);
   ck_assert_ptr_eq(efl_pack_table_content_get(layout, 1, 0), NULL);
   efl_unref(dead);
}
EFL_END_TEST

EFL_START_TEST (efl_ui_table_unpack_and_pack_back)
{
   Eo *a = _mover(win), *b = _mover(win);
   int removed = 0;

   ck_assert(efl_pack_table(layout, a, 0, 0, 1, 1));
   ck_assert(efl_pack_table(layout, b, 1, 0, 1, 1));
   efl_event_callback_add(layout, EFL_CONTAINER_EVENT_CONTENT_REMOVED, _removed_cb, &removed);

   ck_assert(efl_pack_unpack(layout, a));
   ck_assert_int_eq(removed, 1);
   ck_assert_int_eq(efl_content_count(layout), 1);
   ck_assert_int_eq(_iterated(layout, a), 0);
   ck_assert(efl_pack_table(layout, a, 0, 0, 1, 1));
   ck_assert_int_eq(efl_content_count(layout), 2);
   ck_assert_ptr_eq(efl_pack_table_content_get(layout, 0, 0), a);

   ck_assert(efl_pack_unpack_all(layout));
   ck_assert_int_eq(removed, 3);
   ck_assert_int_eq(efl_content_count(layout), 0);
   ck_assert(!efl_invalidated_get(a));
   ck_assert(!efl_invalidated_get(b));
   ck_assert(efl_pack_table(layout, a, 0, 0, 1, 1));
   ck_assert(efl_pack_table(layout, b, 1, 0, 1, 1));

   ck_assert(efl_pack_clear(layout));
   ck_assert_int_eq(efl_content_count(layout), 0);
   ck_assert(efl_invalidated_get(a));
   ck_assert(efl_invalidated_get(b));
}
EFL_END_TEST

static Eo *
_cell_btn(void)
{
   Eo *btn = efl_add(EFL_UI_BUTTON_CLASS, win);

   efl_gfx_hint_size_min_set(btn, EINA_SIZE2D(10, 10));
   return btn;
}

static void
_cell_check(Eo *btn, int col, int colspan, int row, int rowspan)
{
   int c, cs, r, rs;

   ck_assert(efl_pack_table_cell_column_get(layout, btn, &c, &cs));
   ck_assert(efl_pack_table_cell_row_get(layout, btn, &r, &rs));
   ck_assert_int_eq(c, col);
   ck_assert_int_eq(cs, colspan);
   ck_assert_int_eq(r, row);
   ck_assert_int_eq(rs, rowspan);
}

static void
_hint_check(Eo *btn, int col, int row, int colspan, int rowspan)
{
   int c, r, cs, rs;

   efl_gfx_hint_cell_get(btn, &c, &r, &cs, &rs);
   ck_assert_int_eq(c, col);
   ck_assert_int_eq(r, row);
   ck_assert_int_eq(cs, colspan);
   ck_assert_int_eq(rs, rowspan);
}

/* A cell chosen before the child is packed is where pack puts it. */
EFL_START_TEST (efl_ui_table_hint_cell_before_pack)
{
   Eo *btn = _cell_btn();

   efl_gfx_hint_cell_set(btn, 1, 2, 2, 1);
   ck_assert(efl_pack(layout, btn));
   _cell_check(btn, 1, 2, 2, 1);
   ck_assert_ptr_eq(efl_pack_table_content_get(layout, 1, 2), btn);
   _hint_check(btn, 1, 2, 2, 1);
}
EFL_END_TEST

/* Changing the hint of a packed child moves it, and the layout follows. */
EFL_START_TEST (efl_ui_table_hint_cell_move)
{
   Eo *btn = _cell_btn(), *anchor = _cell_btn(), *anchor2 = _cell_btn();
   Eina_Rect before, after;

   // The anchors give the table its 2x2 extent: empty rows and columns take
   // no room.
   efl_gfx_entity_size_set(layout, EINA_SIZE2D(300, 300));
   efl_gfx_hint_size_min_set(layout, EINA_SIZE2D(300, 300));
   efl_ui_table_homogeneous_set(layout, EINA_TRUE, EINA_TRUE);
   ck_assert(efl_pack_table(layout, anchor, 1, 1, 1, 1));
   ck_assert(efl_pack_table(layout, anchor2, 0, 1, 1, 1));
   ck_assert(efl_pack_table(layout, btn, 0, 0, 1, 1));
   efl_canvas_group_calculate(layout);
   before = efl_gfx_entity_geometry_get(btn);

   efl_gfx_hint_cell_set(btn, 1, 0, 1, 1);
   _cell_check(btn, 1, 1, 0, 1);
   ck_assert_ptr_eq(efl_pack_table_content_get(layout, 1, 0), btn);
   ck_assert_ptr_eq(efl_pack_table_content_get(layout, 0, 0), NULL);
   efl_canvas_group_calculate(layout);
   after = efl_gfx_entity_geometry_get(btn);
   ck_assert_int_eq(before.x, 0);
   ck_assert_int_gt(after.x, before.x);

   // An unset hint leaves the child where it is.
   efl_gfx_hint_cell_set(btn, -1, -1, 1, 1);
   _cell_check(btn, 1, 1, 0, 1);
}
EFL_END_TEST

/* The call that gives a cell is the hint, and so are the cell setters. */
EFL_START_TEST (efl_ui_table_pack_table_writes_hint)
{
   Eo *btn = _cell_btn();

   ck_assert(efl_pack_table(layout, btn, 3, 0, 1, 1));
   _hint_check(btn, 3, 0, 1, 1);

   efl_pack_table_cell_column_set(layout, btn, 4, 2);
   _hint_check(btn, 4, 0, 2, 1);
   efl_pack_table_cell_row_set(layout, btn, 5, 3);
   _hint_check(btn, 4, 5, 2, 3);
   _cell_check(btn, 4, 2, 5, 3);
}
EFL_END_TEST

/* Children without a hint fill in order, hinted or not around them. */
EFL_START_TEST (efl_ui_table_hint_cell_unset_fill_order)
{
   Eo *a = _cell_btn(), *b = _cell_btn(), *c = _cell_btn();

   _hint_check(a, -1, -1, 1, 1);
   ck_assert(efl_pack(layout, a));
   ck_assert(efl_pack(layout, b));
   _cell_check(a, 0, 1, 0, 1);
   _cell_check(b, 1, 1, 0, 1);
   // The fill does not write what it chose.
   _hint_check(a, -1, -1, 1, 1);

   efl_gfx_hint_cell_set(c, 5, 5, 1, 1);
   ck_assert(efl_pack(layout, c));
   _cell_check(c, 5, 1, 5, 1);
}
EFL_END_TEST

/* A span over another child is allowed, as for pack_table: both stay. */
EFL_START_TEST (efl_ui_table_hint_cell_overlap)
{
   Eo *a = _cell_btn(), *b = _cell_btn(), *o;
   Eina_Iterator *it;
   int n = 0;

   ck_assert(efl_pack_table(layout, a, 0, 0, 1, 1));
   efl_gfx_hint_cell_set(b, 0, 0, 2, 2);
   ck_assert(efl_pack(layout, b));
   _cell_check(b, 0, 2, 0, 2);
   ck_assert_int_eq(efl_content_count(layout), 2);
   it = efl_pack_table_contents_get(layout, 0, 0, EINA_FALSE);
   EINA_ITERATOR_FOREACH(it, o) n++;
   eina_iterator_free(it);
   ck_assert_int_eq(n, 2);

   // And the same by moving a packed child onto another.
   efl_gfx_hint_cell_set(a, 1, 1, 1, 1);
   _cell_check(a, 1, 1, 1, 1);
   efl_canvas_group_calculate(layout);
}
EFL_END_TEST

/* A column with a negative row is no cell for the hint: the child fills in
 * order. pack_table clamps a negative row to 0, as it always did, and writes
 * what it clamped to. */
EFL_START_TEST (efl_ui_table_hint_cell_negative_row)
{
   Eo *a = _cell_btn(), *b = _cell_btn();

   efl_gfx_hint_cell_set(a, 2, -1, 1, 1);
   ck_assert(efl_pack(layout, a));
   _cell_check(a, 0, 1, 0, 1);
   _hint_check(a, 2, -1, 1, 1);

   ck_assert(efl_pack_table(layout, b, 3, -1, 1, 1));
   _cell_check(b, 3, 1, 0, 1);
   _hint_check(b, 3, 0, 1, 1);
   efl_canvas_group_calculate(layout);
}
EFL_END_TEST

/* A move to an earlier cell moves the fill position back with it. */
EFL_START_TEST (efl_ui_table_hint_cell_move_back_fill_order)
{
   Eo *a = _cell_btn(), *b = _cell_btn(), *c = _cell_btn();

   ck_assert(efl_pack(layout, a));
   ck_assert(efl_pack(layout, b));
   _cell_check(b, 1, 1, 0, 1);
   efl_gfx_hint_cell_set(b, 0, 0, 1, 1);
   ck_assert(efl_pack(layout, c));
   _cell_check(c, 1, 1, 0, 1);
}
EFL_END_TEST

/* The hint stays with an unpacked child: the next table places it there. */
EFL_START_TEST (efl_ui_table_hint_cell_survives_unpack)
{
   Eo *c = _cell_btn();
   Eo *t2 = efl_add(EFL_UI_TABLE_CLASS, win);
   int col, colspan;

   ck_assert(efl_pack_table(layout, c, 3, 0, 1, 1));
   ck_assert(efl_pack_unpack(layout, c));
   _hint_check(c, 3, 0, 1, 1);
   ck_assert(efl_pack(t2, c));
   ck_assert(efl_pack_table_cell_column_get(t2, c, &col, &colspan));
   ck_assert_int_eq(col, 3);
   ck_assert_ptr_eq(efl_pack_table_content_get(t2, 3, 0), c);
}
EFL_END_TEST

/* The hint goes with the child to the next table, and only the table that
 * holds it follows a change. */
EFL_START_TEST (efl_ui_table_hint_cell_between_tables)
{
   Eo *c = _cell_btn();
   Eo *t2 = efl_add(EFL_UI_TABLE_CLASS, win);

   ck_assert(efl_pack_table(layout, c, 1, 1, 1, 1));
   ck_assert(efl_pack_unpack(layout, c));
   ck_assert(efl_pack(t2, c));
   ck_assert_ptr_eq(efl_pack_table_content_get(t2, 1, 1), c);

   efl_gfx_hint_cell_set(c, 4, 2, 1, 1);
   ck_assert_ptr_eq(efl_pack_table_content_get(t2, 4, 2), c);
   ck_assert_ptr_eq(efl_pack_table_content_get(layout, 4, 2), NULL);
   ck_assert_int_eq(efl_content_count(layout), 0);
   ck_assert_int_eq(efl_pack_table_columns_get(layout), 0);
   ck_assert_int_eq(efl_pack_table_rows_get(layout), 0);
}
EFL_END_TEST

/* A change of the spans alone moves the child too. */
EFL_START_TEST (efl_ui_table_hint_cell_span_change)
{
   Eo *btn = _cell_btn();

   ck_assert(efl_pack_table(layout, btn, 1, 1, 1, 1));
   efl_gfx_hint_cell_set(btn, 1, 1, 3, 2);
   _cell_check(btn, 1, 3, 1, 2);
   ck_assert_int_eq(efl_pack_table_columns_get(layout), 4);
   ck_assert_int_eq(efl_pack_table_rows_get(layout), 3);

   efl_gfx_hint_cell_set(btn, 1, 1, 1, 1);
   _cell_check(btn, 1, 1, 1, 1);
   ck_assert_int_eq(efl_pack_table_columns_get(layout), 2);
   ck_assert_int_eq(efl_pack_table_rows_get(layout), 2);
}
EFL_END_TEST

/* A span too large to hold is cut when the hint packs the child, and the
 * hint says what the table holds. */
EFL_START_TEST (efl_ui_table_hint_cell_huge_span_at_pack)
{
   Eo *a = _cell_btn(), *b = _cell_btn();

   efl_gfx_hint_cell_set(a, 5, 0, INT_MAX, 1);
   ck_assert(efl_pack(layout, a));
   _cell_check(a, 5, INT_MAX - 5, 0, 1);
   _hint_check(a, 5, 0, INT_MAX - 5, 1);

   efl_gfx_hint_cell_set(b, 0, 7, 1, INT_MAX);
   ck_assert(efl_pack(layout, b));
   _cell_check(b, 0, 1, 7, INT_MAX - 7);
   _hint_check(b, 0, 7, 1, INT_MAX - 7);
}
EFL_END_TEST

/* The same cut when the hint of a packed child moves it. */
EFL_START_TEST (efl_ui_table_hint_cell_huge_span_at_change)
{
   Eo *btn = _cell_btn();

   ck_assert(efl_pack_table(layout, btn, 5, 0, 1, 1));
   efl_gfx_hint_cell_set(btn, 5, 0, INT_MAX, 1);
   _cell_check(btn, 5, INT_MAX - 5, 0, 1);
   _hint_check(btn, 5, 0, INT_MAX - 5, 1);

   efl_gfx_hint_cell_set(btn, 2, 3, 1, INT_MAX);
   _cell_check(btn, 2, 1, 3, INT_MAX - 3);
   _hint_check(btn, 2, 3, 1, INT_MAX - 3);
}
EFL_END_TEST

/* A child the table holds is not packed a second time by its hint. */
EFL_START_TEST (efl_ui_table_hint_cell_pack_of_packed_child)
{
   Eo *btn = _cell_btn();

   ck_assert(efl_pack_table(layout, btn, 1, 0, 1, 1));
   efl_gfx_hint_cell_set(btn, 3, 0, 1, 1);
   EXPECT_ERROR_START;
   ck_assert(!efl_pack(layout, btn));
   EXPECT_ERROR_END;
   _cell_check(btn, 3, 1, 0, 1);
   ck_assert_int_eq(efl_content_count(layout), 1);
}
EFL_END_TEST

void efl_ui_test_table(TCase *tc)
{
   tcase_add_checked_fixture(tc, layout_setup, NULL);
   tcase_add_test(tc, efl_ui_table_class_check);
   tcase_add_test(tc, efl_ui_table_size);
   tcase_add_test(tc, efl_ui_table_layout_update);
   tcase_add_test(tc, efl_ui_table_layout_update_pack);
   tcase_add_test(tc, efl_ui_table_layout_update_matrix);
   tcase_add_test(tc, efl_ui_table_pack_table);
   tcase_add_test(tc, efl_ui_table_properties);
   tcase_add_test(tc, efl_ui_table_child_taken_by_a_box);
   tcase_add_test(tc, efl_ui_table_child_taken_as_content);
   tcase_add_test(tc, efl_ui_table_child_taken_as_sub_object);
   tcase_add_test(tc, efl_ui_table_child_deleted_after_being_taken);
   tcase_add_test(tc, efl_ui_table_child_of_another_table_is_refused);
   tcase_add_test(tc, efl_ui_table_child_deleted_but_referenced);
   tcase_add_test(tc, efl_ui_table_unpack_and_pack_back);
   tcase_add_test(tc, efl_ui_table_hint_cell_before_pack);
   tcase_add_test(tc, efl_ui_table_hint_cell_move);
   tcase_add_test(tc, efl_ui_table_pack_table_writes_hint);
   tcase_add_test(tc, efl_ui_table_hint_cell_unset_fill_order);
   tcase_add_test(tc, efl_ui_table_hint_cell_overlap);
   tcase_add_test(tc, efl_ui_table_hint_cell_negative_row);
   tcase_add_test(tc, efl_ui_table_hint_cell_move_back_fill_order);
   tcase_add_test(tc, efl_ui_table_hint_cell_survives_unpack);
   tcase_add_test(tc, efl_ui_table_hint_cell_between_tables);
   tcase_add_test(tc, efl_ui_table_hint_cell_span_change);
   tcase_add_test(tc, efl_ui_table_hint_cell_huge_span_at_pack);
   tcase_add_test(tc, efl_ui_table_hint_cell_huge_span_at_change);
   tcase_add_test(tc, efl_ui_table_hint_cell_pack_of_packed_child);
   tcase_add_test(tc, efl_ui_table_pack_table_at_construction);
}
