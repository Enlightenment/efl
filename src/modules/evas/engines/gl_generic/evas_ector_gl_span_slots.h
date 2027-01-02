#ifndef EVAS_ECTOR_GL_SPAN_SLOTS_H
#define EVAS_ECTOR_GL_SPAN_SLOTS_H

#include <stdint.h>
#include <Eina.h>

/* Where the rows of spans are in the page texture.  The page is cut in strips,
 * each for one width of rows.  Slots are only added: rows that a queued draw
 * reads never move.  When there is no room left, the caller has what is queued
 * drawn, then starts over with evas_gl_span_slots_reset(). */

#define SPAN_SLOTS_MAX    1024
#define SPAN_SLOTS_WIDTHS 5     // 4, 8, 16, 32 and 64 texels

typedef struct _Span_Slot
{
   uint64_t       key;
   unsigned short x, y, w, rows;
} Span_Slot;

typedef struct _Span_Slots
{
   Span_Slot      table[SPAN_SLOTS_MAX * 2]; // open addressing, never over half full
   struct
   {
      unsigned short x, y;
      Eina_Bool      open;
   } strips[SPAN_SLOTS_WIDTHS];
   unsigned int   generation; // changes when the slots given before no longer hold
   unsigned short count;
   unsigned short w, h, used_w;
} Span_Slots;

void evas_gl_span_slots_reset(Span_Slots *slots, int w, int h);
const Span_Slot *evas_gl_span_slots_find(const Span_Slots *slots, uint64_t key, int w, int rows);
/* The slot of key, added if needed, NULL when there is no room for it. */
const Span_Slot *evas_gl_span_slots_add(Span_Slots *slots, uint64_t key, int w, int rows);

#endif
