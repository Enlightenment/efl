#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <string.h>

#include "evas_ector_gl_span_slots.h"

// Over all pages, so that a new page never repeats the generation of an old one.
static unsigned int _generation = 0;

static unsigned int
_slot_at(const Span_Slots *slots, uint64_t key, int w, int rows)
{
   unsigned int at = key % EINA_C_ARRAY_LENGTH(slots->table);
   const Span_Slot *slot;

   for (slot = &slots->table[at]; slot->rows; slot = &slots->table[at])
     {
        if ((slot->key == key) && (slot->w == w) && (slot->rows == rows)) break;
        at = (at + 1) % EINA_C_ARRAY_LENGTH(slots->table);
     }
   return at;
}

static Eina_Bool
_slot_place(Span_Slots *slots, int w, int rows, Span_Slot *slot)
{
   int strip = 0, strip_w = 4;

   while (strip_w < w)
     {
        strip_w *= 2;
        strip++;
     }
   if ((strip >= SPAN_SLOTS_WIDTHS) || (rows > slots->h)) return EINA_FALSE;

   if ((!slots->strips[strip].open) || (slots->strips[strip].y + rows > slots->h))
     {
        if (slots->used_w + strip_w > slots->w) return EINA_FALSE;
        slots->strips[strip].x = slots->used_w;
        slots->strips[strip].y = 0;
        slots->strips[strip].open = EINA_TRUE;
        slots->used_w += strip_w;
     }
   slot->x = slots->strips[strip].x;
   slot->y = slots->strips[strip].y;
   slots->strips[strip].y += rows;
   return EINA_TRUE;
}

void
evas_gl_span_slots_reset(Span_Slots *slots, int w, int h)
{
   memset(slots, 0, sizeof(*slots));
   slots->generation = ++_generation;
   slots->w = w;
   slots->h = h;
}

const Span_Slot *
evas_gl_span_slots_find(const Span_Slots *slots, uint64_t key, int w, int rows)
{
   const Span_Slot *slot = &slots->table[_slot_at(slots, key, w, rows)];

   return slot->rows ? slot : NULL;
}

const Span_Slot *
evas_gl_span_slots_add(Span_Slots *slots, uint64_t key, int w, int rows)
{
   Span_Slot *slot;

   if ((w <= 0) || (rows <= 0)) return NULL;
   slot = &slots->table[_slot_at(slots, key, w, rows)];
   if (slot->rows) return slot;
   if (slots->count == SPAN_SLOTS_MAX) return NULL;
   if (!_slot_place(slots, w, rows, slot)) return NULL;
   slot->key = key;
   slot->w = w;
   slot->rows = rows;
   slots->count++;
   return slot;
}
