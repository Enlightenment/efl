#ifndef _EVAS_ENGINE_BUFFER_H
#define _EVAS_ENGINE_BUFFER_H

#define EVAS_ENGINE_BUFFER_DEPTH_ARGB32 0
#define EVAS_ENGINE_BUFFER_DEPTH_BGRA32 1
#define EVAS_ENGINE_BUFFER_DEPTH_RGB24  2
#define EVAS_ENGINE_BUFFER_DEPTH_BGR24  3
#define EVAS_ENGINE_BUFFER_DEPTH_RGB32  4

typedef struct _Evas_Engine_Info_Buffer Evas_Engine_Info_Buffer;

struct _Evas_Engine_Info_Buffer
{
   /* PRIVATE - don't mess with this baby or evas will poke its tongue out */
   /* at you and make nasty noises */
   Evas_Engine_Info magic;

   struct {
      int   depth_type;

      void      *dest_buffer;
      int        dest_buffer_row_bytes;

      Eina_Bool  use_color_key : 1;
      int        alpha_threshold;
      int        color_key_r;
      int        color_key_g;
      int        color_key_b;
      struct {
	 void * (*new_update_region) (int x, int y, int w, int h, int *row_bytes);
	 void   (*free_update_region) (int x, int y, int w, int h, void *data);
 	 void * (*switch_buffer) (void *data, void *dest_buffer);
      } func;

      void *switch_data;
   } info;

   /* non-blocking or blocking mode */
   Evas_Engine_Render_Mode render_mode;

#ifdef EFL_BETA_API_SUPPORT
   /* Internal: for ecore_evas_buffer_render_into(), not for other users of
    * the engine.  The last member, and the engine makes the info itself, so
    * a caller built without the beta API sees the same struct up to here. */
   struct {
      /* Makes the renders that follow draw in dest, of row_bytes bytes a row
       * (at least 4 times the width of the output, and a multiple of 4,
       * dest aligned to 4), until end(). The buffer of the
       * output is left as it is, and so is what the engine knows of its own
       * renders: the first frame it has still to draw whole, and the areas
       * of its last renders. What the output has to redraw is not left: the
       * renders into dest take it, and whoever draws in both adds as damage
       * what the other took. EINA_FALSE for an output that cannot be drawn
       * in this way: one that is not 32 bits a pixel, or that has
       * switch_buffer or new_update_region. */
      Eina_Bool (*begin)(Evas_Engine_Info_Buffer *info, void *dest, int row_bytes);
      /* Ends it. EINA_FALSE if the output was replaced since
       * begin(), whose renders after that went to its own
       * buffer. */
      Eina_Bool (*end)(Evas_Engine_Info_Buffer *info);
   } render_into;
#endif
};
#endif


