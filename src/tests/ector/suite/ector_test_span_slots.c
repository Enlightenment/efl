#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdlib.h>

#include "evas_ector_gl_span_slots.h"
#include "ector_suite.h"

EFL_START_TEST(span_slots_find_what_was_added)
{
   Span_Slots *slots = calloc(1, sizeof(*slots));
   const Span_Slot *slot;

   evas_gl_span_slots_reset(slots, 512, 1024);
   ck_assert_ptr_null(evas_gl_span_slots_find(slots, 42, 5, 32));
   slot = evas_gl_span_slots_add(slots, 42, 5, 32);
   ck_assert_ptr_nonnull(slot);
   ck_assert_ptr_eq(evas_gl_span_slots_find(slots, 42, 5, 32), slot);
   ck_assert_ptr_eq(evas_gl_span_slots_add(slots, 42, 5, 32), slot);
   ck_assert_ptr_null(evas_gl_span_slots_find(slots, 42, 5, 31));
   ck_assert_ptr_null(evas_gl_span_slots_find(slots, 42, 4, 32));
   free(slots);
}
EFL_END_TEST

EFL_START_TEST(span_slots_never_overlap)
{
   Span_Slots *slots = calloc(1, sizeof(*slots));
   unsigned char *used = calloc(512, 1024);
   const Span_Slot *slot;
   uint64_t key;
   int x, y;

   evas_gl_span_slots_reset(slots, 512, 1024);
   for (key = 1; (slot = evas_gl_span_slots_add(slots, key, 1 + ((key * 7) % 64), 1 + ((key * 13) % 200))); key++)
     {
        ck_assert_int_le(slot->x + slot->w, 512);
        ck_assert_int_le(slot->y + slot->rows, 1024);
        for (y = slot->y; y < slot->y + slot->rows; y++)
          {
             for (x = slot->x; x < slot->x + slot->w; x++)
               {
                  ck_assert(!used[(y * 512) + x]);
                  used[(y * 512) + x] = 1;
               }
          }
     }
   ck_assert_uint_gt(key, 8);
   free(used);
   free(slots);
}
EFL_END_TEST

EFL_START_TEST(span_slots_reset_forgets_and_tells)
{
   Span_Slots *slots = calloc(1, sizeof(*slots));
   Span_Slots *other = calloc(1, sizeof(*other));
   unsigned int before;

   evas_gl_span_slots_reset(slots, 512, 1024);
   evas_gl_span_slots_add(slots, 42, 5, 32);
   before = slots->generation;
   evas_gl_span_slots_reset(slots, 512, 1024);
   ck_assert_uint_ne(slots->generation, before);
   ck_assert_ptr_null(evas_gl_span_slots_find(slots, 42, 5, 32));
   ck_assert_ptr_null(evas_gl_span_slots_add(slots, 1, 5, 1025));
   ck_assert_ptr_null(evas_gl_span_slots_add(slots, 1, 65, 1));
   // A page made later does not repeat a generation.
   evas_gl_span_slots_reset(other, 512, 1024);
   ck_assert_uint_ne(other->generation, slots->generation);
   ck_assert_uint_ne(other->generation, before);
   free(other);
   free(slots);
}
EFL_END_TEST

EFL_START_TEST(span_slots_table_never_fills)
{
   Span_Slots *slots = calloc(1, sizeof(*slots));
   uint64_t key;

   evas_gl_span_slots_reset(slots, 512, 4096);
   for (key = 1; evas_gl_span_slots_add(slots, key * (SPAN_SLOTS_MAX * 2), 4, 1); key++) ;
   ck_assert_uint_eq(key - 1, SPAN_SLOTS_MAX);
   ck_assert_ptr_null(evas_gl_span_slots_find(slots, 7, 4, 1));
   // What is there is still given when it is asked for again.
   ck_assert_ptr_nonnull(evas_gl_span_slots_add(slots, SPAN_SLOTS_MAX * 2, 4, 1));
   free(slots);
}
EFL_END_TEST

void
ector_test_span_slots(TCase *tc)
{
   tcase_add_test(tc, span_slots_find_what_was_added);
   tcase_add_test(tc, span_slots_never_overlap);
   tcase_add_test(tc, span_slots_reset_forgets_and_tells);
   tcase_add_test(tc, span_slots_table_never_fills);
}
