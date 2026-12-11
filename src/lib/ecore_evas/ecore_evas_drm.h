#ifndef ECORE_EVAS_DRM_H_
# define ECORE_EVAS_DRM_H_

#define EFL_INTERNAL_UNSTABLE
# include "Evas_Internal.h"
# include "Ecore_Evas.h"

typedef struct _Ecore_Evas_Interface_Drm Ecore_Evas_Interface_Drm;

struct _Ecore_Evas_Interface_Drm
{
   Ecore_Evas_Interface base;
   /* Only a canvas made by ecore_evas_gl_drm_offscreen_new() has it */
   void (*frame_callbacks_set)(Ecore_Evas *ee, Ecore_Evas_Gl_Drm_Frame_Cb frame_func,
                               Ecore_Evas_Gl_Drm_Buffer_Free_Cb buffer_free_func,
                               const void *data);
   void (*tick_callbacks_set)(Ecore_Evas *ee, Ecore_Evas_Gl_Drm_Tick_Cb begin,
                              Ecore_Evas_Gl_Drm_Tick_Cb end, const void *data);
   void (*tick)(Ecore_Evas *ee, double loop_time);
   /* The functions of the canvas that renders into targets, version 5 */
   Ecore_Evas_Gl_Drm_Target *(*target_new)(Ecore_Evas *ee, const Ecore_Evas_Gl_Drm_Dmabuf *dmabuf);
   Eina_Bool (*render_into)(Ecore_Evas *ee, Ecore_Evas_Gl_Drm_Target *target,
                            const Eina_Rectangle *stale, unsigned int stale_count);
   Eina_Bool (*target_modifiers_get)(const Ecore_Evas *ee, unsigned int format,
                                     uint64_t **modifiers, unsigned int *count);
   Eina_Bool (*node_get)(const Ecore_Evas *ee, dev_t *node);
   /* Version 6. Only the canvas of a device has it */
   Eina_Bool (*render_node_get)(const Ecore_Evas *ee, char **path);
};

/* What the library reads of a frame; the module that made it puts it
 * first in what it allocates. */
struct _Ecore_Evas_Gl_Drm_Frame
{
   void (*release)(Ecore_Evas_Gl_Drm_Frame *frame);
   Eina_Bool (*dmabuf_get)(const Ecore_Evas_Gl_Drm_Frame *frame, Ecore_Evas_Gl_Drm_Dmabuf *dmabuf);
   Eina_Bool (*pixels_read)(const Ecore_Evas_Gl_Drm_Frame *frame, int x, int y, int w, int h,
                            void *pixels, int stride);
   uint64_t buffer_id;
   double time;
   int w, h;
};

/* What the library reads of a target; the module that made it puts it
 * first in what it allocates. */
struct _Ecore_Evas_Gl_Drm_Target
{
   void (*free)(Ecore_Evas_Gl_Drm_Target *target);
   int w, h;
};

#endif
