#ifndef _EVAS_ENGINE_GL_DRM_H
# define _EVAS_ENGINE_GL_DRM_H

#include "../gl_generic/Evas_Engine_GL_Shared.h"

# include <Ecore_Drm2.h>
# include <gbm.h>
# include <stdint.h>

typedef struct _Evas_Engine_Info_GL_Drm Evas_Engine_Info_GL_Drm;

/* A finished frame, handed to Evas_Engine_Info_GL_Drm.frame.func.
 *
 * Only these fields may be read.  The frame belongs to the engine and
 * is given back, exactly once, with
 * Evas_Engine_Info_GL_Drm.func.frame_release(). */
typedef struct _Evas_Engine_GL_Drm_Frame Evas_Engine_GL_Drm_Frame;

/* How a frame is laid out as a dmabuf, filled by func.frame_dmabuf_get(). */
typedef struct _Evas_Engine_GL_Drm_Dmabuf Evas_Engine_GL_Drm_Dmabuf;

/* Something a canvas with no device renders into, made by func.target_new().
 * Only these fields may be read. */
typedef struct _Evas_Engine_GL_Drm_Target Evas_Engine_GL_Drm_Target;

struct _Evas_Engine_GL_Drm_Target
{
   /* The size of the buffer in pixels */
   int w, h;
};

struct _Evas_Engine_GL_Drm_Dmabuf
{
   /* Of every plane: the one the driver gave the buffer, or
    * DRM_FORMAT_MOD_LINEAR for a buffer made linear with no modifier to
    * choose from, for which gbm answers DRM_FORMAT_MOD_INVALID and would
    * leave an importer to guess.  Never DRM_FORMAT_MOD_INVALID, but for a
    * canvas with a device, or one that left the layout to the driver: no
    * modifier is chosen for its buffers, and it is what gbm_bo_get_modifier() answers,
    * which is DRM_FORMAT_MOD_INVALID when the driver has none to tell.  An
    * importer then takes the layout the driver gives such a buffer, as it
    * does a buffer of a client that gave no modifier. */
   uint64_t modifier;
   /* Of the first plane_count planes, -1 for the others.  Descriptors made
    * for this call that the caller closes.  The planes of a buffer are
    * mostly one dmabuf, told apart by offset. */
   int fd[4];
   unsigned int stride[4];
   unsigned int offset[4];
   /* A DRM fourcc */
   unsigned int format;
   int w, h;
   unsigned int plane_count;
};

struct _Evas_Engine_GL_Drm_Frame
{
   /* The buffer holding the frame.  It is always XRGB8888.  With no
    * info.modifiers it is linear, made with GBM_BO_USE_LINEAR, whatever
    * gbm_bo_get_modifier() says (DRM_FORMAT_MOD_INVALID): a consumer can
    * map it or export it without a modifier.  With info.modifiers it has
    * the layout the driver chose among them, which may be tiled or
    * compressed and which only an import by a device that knows it, or
    * gbm_bo_map(), can read.  func.frame_dmabuf_get() reports its layout.
    * A canvas with a device has buffers made for scanout instead, of the
    * layout the driver gives them.  Its rows run top to bottom.  A reader
    * must import the dmabuf or bracket its mapping with DMA_BUF_IOCTL_SYNC
    * to wait for the GPU.
    * NULL once the output that drew it has been resized or freed: the
    * buffer is gone with it. */
   struct gbm_bo *bo;
   /* Names the buffer, not the frame: the engine cycles through a few
    * buffers and the same buffer always comes back with the same id, so a
    * consumer can cache what it derived from it.  Never reused.
    * Evas_Engine_Info_GL_Drm.frame.buffer_free() says when the buffer is
    * gone. */
   uint64_t id;
   /* The size of the buffer in pixels.  Still valid when bo is NULL. */
   int w, h;
};

struct _Evas_Engine_Info_GL_Drm
{
   /* PRIVATE - don't mess with this baby or evas will poke its tongue out */
   /* at you and make nasty noises */
   Evas_Engine_Info magic;

   struct
     {
        struct gbm_device *gbm;
        /* Filled by the engine: the surface the canvas draws on, NULL while
         * it has none.  A resize makes another one. */
        struct gbm_surface *surface;

        Ecore_Drm2_Device *dev;
        int bpp;
        unsigned int rotation, depth;
        unsigned int format, flags;

        Ecore_Drm2_Output *output;

        /* DRM node to render on when dev is NULL, -1 otherwise.  Use a
         * render node: nothing here needs, or opens, a card node.  The
         * engine does not own the descriptor and does not close it, but
         * it must stay open while any canvas uses it, and every canvas
         * of the process must use the same one.  With dev NULL, also set
         * format to DRM_FORMAT_XRGB8888, as for a device, and leave
         * rotation at 0: a rotated canvas needs a device. */
        int fd;

        /* The DRM format modifiers the consumer can take for the frames
         * when dev is NULL: modifier_count of them, in no order of
         * preference.  NULL and 0, or DRM_FORMAT_MOD_LINEAR alone, make
         * linear frames, which anything can import and which can be mapped
         * and read row by row.  DRM_FORMAT_MOD_INVALID alone leaves the
         * layout to the driver, as for a window: the fastest to draw in,
         * for a consumer that reads the frames with the GPU or not at all.
         *
         * The engine keeps those that the driver lists for XRGB8888 with
         * EGL_EXT_image_dma_buf_import_modifiers and that are not external
         * only (which says how a dmabuf is sampled, not that it can be drawn
         * in), proves what is left by allocating a buffer of the size of the
         * output with it, makes the buffers with it and lets the driver
         * pick.  DRM_FORMAT_MOD_LINEAR in the list is always honoured, even
         * by a driver that does not list it.  If none is left, or the gbm of
         * the system cannot make a surface with modifiers, the output is not
         * made: the consumer may try again with another list or with linear.
         *
         * A resize proves the list again at the new size.  If it fails the
         * output goes on linear for good when linear was wanted, even at
         * a size that the list could be had at again; otherwise it gets
         * no buffer, so no frame, until the size changes, and the engine
         * logs an error once for it.  The array is only read while the
         * output is made, which any later evas_engine_info_set() may do
         * again, so it must stay valid as long as the canvas lives. */
        const uint64_t *modifiers;
        unsigned int modifier_count;

        Eina_Bool destination_alpha : 1;
        Eina_Bool vsync : 1;
        Eina_Bool indirect : 1;
        Evas_Engine_Info_Gl_Swap_Mode swap_mode : 4;
     } info;

   struct
     {
        void (*pre_swap)(void *data, Evas *evas);
        void (*post_swap)(void *data, Evas *evas);
        void *data;
     } callback;

   /* non-blocking or blocking mode */
   Evas_Engine_Render_Mode render_mode;

   /* Frame delivery.  A canvas with a device also presents its frames: the
    * flip of each is asked of KMS right after func returns, so func has the
    * frame before the screen does.  Unless noted, what follows is for both.
    *
    * func runs on the main loop, from inside the render, after the buffer
    * was swapped.  It must not render, resize or free the canvas.  The
    * frame is locked: the engine does not draw into its buffer until
    * func.frame_release() is called on it, which may be done from func or
    * later from the main loop, and must be done exactly once, before
    * evas_shutdown().  The buffer of a canvas with a device goes back to
    * the surface only when KMS is done with it as well, whichever comes
    * last; a consumer that holds frames is no reason for KMS to lose the
    * buffer it shows.  A frame whose buffer is not valid any more because
    * the output was resized or freed is still released the same way.
    * Without a func the frames are released at once and the first frame
    * given to a func set later is a whole one.  A canvas with a device that
    * is rotated gives no frame at all (the buffers are rotated), and the
    * first one after it is upright again is a whole one.
    *
    * damage is what changed since the frame given to func before, in
    * canvas coordinates (origin at the top left), and does not depend on
    * how many buffers the engine cycles through.  It covers the whole
    * canvas for the first frame, after a resize and after a skipped
    * render, and may cover more than what changed.  It is only valid
    * during the call.
    *
    * The engine draws a frame only when it has a free buffer.  A consumer
    * that holds frames back long enough to hold them all makes the engine
    * skip renders, without blocking.  A canvas with a device skips them
    * only while the consumer holds a frame: it then never takes back the
    * buffer on screen to draw in, as it does when no consumer is in the
    * way, and what it skipped is drawn by the next render that has a buffer,
    * as a whole frame.  Evas counts a skipped render as
    * drawn, so its changes are not drawn again by themselves: after
    * releasing a frame that followed a skipped render, the consumer has to
    * add damage (evas_damage_rectangle_add()) and render to get them.  The
    * frame that comes then is a whole one.  Holding fewer frames than the
    * engine has buffers is not noticed.  A consumer that does not want a
    * render skipped asks func.frame_buffer_available() first and renders
    * only when it answers EINA_TRUE: nothing is lost then, and the
    * damage stays what changed.
    *
    * buffer_free runs once for each buffer that was given to func, when
    * the buffer is destroyed: the output is resized, reconfigured or
    * freed.  It also runs for a buffer whose frame the consumer still
    * holds, which is still to be released; the frame has no bo then.  It
    * never runs for a buffer that was not given to func, such as one
    * drawn while func was NULL.  It runs on the main loop, from inside
    * the resize or the free, before the engine draws a first frame of the
    * new size, and the same restrictions as for func apply.  It is
    * looked up when the buffer is destroyed, not when it was given:
    * the consumer that changes it, or data, is told nothing of the
    * buffers the previous one knew.  id is the one of the frame. */
   struct
     {
        void (*func)(void *data, Evas_Engine_GL_Drm_Frame *frame,
                     const Eina_Rectangle *damage, unsigned int damage_count);
        void (*buffer_free)(void *data, uint64_t id);
        void *data;
     } frame;

   /* Filled by the engine when the info is created.  The info goes with
    * the canvas and the frames may outlive it: keep the pointer. */
   struct
     {
        void (*frame_release)(Evas_Engine_GL_Drm_Frame *frame);
        /* EINA_TRUE when a render started now has a buffer to draw in,
         * EINA_FALSE when the engine would skip it.  For a canvas with a
         * device it is EINA_TRUE while the consumer holds no frame, and
         * EINA_FALSE while KMS has not let go of a buffer that it holds and
         * the frames held leave none: the page flip event that releases it
         * makes it EINA_TRUE.  The answer changes when a render delivers a
         * frame, when the consumer releases one and when the canvas is
         * resized, and it tells how many buffers the engine has without
         * assuming a number. */
        Eina_Bool (*frame_buffer_available)(const Evas_Engine_Info_GL_Drm *info);
        /* Exports the buffer of a frame as a dmabuf.  Fresh descriptors
         * come with each call, and they stay valid after the frame is
         * released or its canvas resized; only what they hold is the
         * frame's until it is released.  The GPU may still be drawing when
         * this returns, and no fence is given: an importer waits by
         * importing the dmabuf, and a reader that maps it brackets the
         * mapping with DMA_BUF_IOCTL_SYNC.  EINA_FALSE, and dmabuf left
         * alone, when the buffer is gone or cannot be exported. */
        Eina_Bool (*frame_dmabuf_get)(const Evas_Engine_GL_Drm_Frame *frame,
                                      Evas_Engine_GL_Drm_Dmabuf *dmabuf);
        /* Copies the rectangle x, y, w x h of the buffer of a frame, with
         * the origin at its top left, into pixels: rows top to bottom,
         * stride bytes apart (at least w * 4), each
         * pixel a 32-bit word of DRM_FORMAT_ARGB8888 with an alpha of 0xff.
         * The GPU copies, with the context of the canvas, and the pixels
         * are in memory when this returns, what was drawn into the frame
         * included; the buffer is not mapped.  The GL state of the engine
         * is left as it was.  EINA_FALSE, and nothing written, when the
         * buffer is gone, the rectangle is empty or not inside the frame,
         * or the stride is under w * 4.  EINA_FALSE when the GPU fails to
         * read as well, and then the content of the rectangle is undefined,
         * some rows of it may have been written. */
        Eina_Bool (*frame_pixels_read)(const Evas_Engine_GL_Drm_Frame *frame,
                                       int x, int y, int w, int h,
                                       void *pixels, int stride);
        /* Makes something that the canvas of info can render into of a
         * dmabuf: of a DRM_FORMAT_XRGB8888 buffer of any layout the driver
         * can draw in, whose rows run top to bottom.  The descriptors are
         * not kept, and stay the caller's.  NULL when the buffer cannot be
         * drawn into.  The target belongs to the caller, who frees it with
         * func.target_free(), before or after the canvas: the canvas takes
         * what it made for the target when it goes, and the target is then
         * of no use. */
        Evas_Engine_GL_Drm_Target *(*target_new)(Evas_Engine_Info_GL_Drm *info,
                                                 const Evas_Engine_GL_Drm_Dmabuf *dmabuf);
        void (*target_free)(Evas_Engine_GL_Drm_Target *target);
        /* Makes the render that the main loop of the canvas is about to do
         * (evas_render_updates()) draw into target, and not into the
         * buffers of the canvas, until func.target_render_end().  What it
         * draws is what the canvas has to draw, which the caller makes the
         * stale areas of target a part of by adding them as damage.  Evas
         * rounds the areas it redraws up to its tiles and joins near ones, as
         * it does for every render, and what that adds is drawn as the canvas
         * shows it.  A render into a target gives no frame to frame.func, does not swap,
         * leaves the state the engine keeps for the surface it draws on as
         * it was (the areas it drew in the last frames, what age says which
         * of them its buffers need, and that its render was skipped), and
         * ends with the GPU done.  EINA_FALSE when target is not of this
         * canvas, when another target is being drawn in, or when its context
         * is not usable.  It is not for the engine to tell that the canvas
         * is in the middle of a render of its own: the caller does not nest
         * the two. */
        Eina_Bool (*target_render_begin)(Evas_Engine_Info_GL_Drm *info,
                                         Evas_Engine_GL_Drm_Target *target);
        /* Ends what func.target_render_begin() began, with the draws that
         * follow going to the buffers of the canvas again.  EINA_FALSE when
         * the output was replaced meanwhile (a change of its depth does
         * that): the render went on in the buffers of the new output, and
         * what is in the target is not what the canvas shows.  The targets
         * of the canvas went with the old output, and func.target_render_begin()
         * refuses them: they are to be made again. */
        Eina_Bool (*target_render_end)(Evas_Engine_Info_GL_Drm *info);
        /* The modifiers that a target of format can have, in a new array that
         * the caller frees: those that the driver lists for it with
         * EGL_EXT_image_dma_buf_import_modifiers and that are not external
         * only, and DRM_FORMAT_MOD_LINEAR.  EINA_FALSE for a format that
         * cannot be drawn into: only DRM_FORMAT_XRGB8888 can, and no format
         * can with a context that lacks GL_OES_EGL_image, which no target
         * can be made with. */
        Eina_Bool (*target_modifiers_get)(Evas_Engine_Info_GL_Drm *info, unsigned int format,
                                          uint64_t **modifiers, unsigned int *count);
     } func;
};

#endif
