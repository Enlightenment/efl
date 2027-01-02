#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <unistd.h>
#ifndef _WIN32
# include <errno.h>
# include <fcntl.h>
# include <signal.h>
# include <sys/wait.h>
#endif

#include <Evas.h>
#include <Ecore.h>

#include "evas_buffer_helper.h"
#include "evas_suite.h"

#ifndef _WIN32

#define VG_SIZE 64

typedef struct
{
   Evas *canvas;
   Eo *vg;
   Eo *shape;
} Vg_Canvas;

static Eina_Bool
_vg_pixel_is(Vg_Canvas *vc, int x, int y, unsigned int color)
{
   unsigned int *pixels = canvas_buffer(vc->canvas);

   return pixels && (pixels[(y * VG_SIZE) + x] == color);
}

/* Draws a square of the given side and color in the corner of the canvas, with
 * the software renderer of vector shapes, which prepares the shape in
 * threads. */
static void
_vg_square_draw(Vg_Canvas *vc, int side, int r, int g, int b)
{
   efl_gfx_path_reset(vc->shape);
   efl_gfx_path_append_rect(vc->shape, 0, 0, side, side, 0, 0);
   efl_gfx_color_set(vc->shape, r, g, b, 255);
   evas_render(vc->canvas);
}

/* Forks, runs check in the child, and returns what the child told of it. */
static Eina_Bool
_fork_check(Eina_Bool (*check)(Vg_Canvas *vc), Vg_Canvas *vc)
{
   Eina_Bool ok;
   int fds[2];
   pid_t pid;

   if (pipe(fds)) return EINA_FALSE;
   fcntl(fds[0], F_SETFL, O_NONBLOCK);
   pid = fork();
   if (pid == 0)
     {
        char verdict;

        close(fds[0]);
        ecore_fork_reset();
        verdict = check(vc) ? 'K' : 'F';
        if (write(fds[1], &verdict, 1) != 1) _exit(1);
        _exit(0);
     }
   close(fds[1]);
   ok = (pid != -1) && efl_test_fork_verdict_read(fds[0]);
   close(fds[0]);
   if (pid != -1)
     {
        /* A child that answered exits by itself: valgrind checks it then. */
        if (!ok) kill(pid, SIGKILL);
        waitpid(pid, NULL, 0);
     }
   return ok;
}

static Eina_Bool
_vg_child_check(Vg_Canvas *vc)
{
   _vg_square_draw(vc, VG_SIZE / 2, 255, 0, 0);
   return _vg_pixel_is(vc, 4, 4, 0xffff0000);
}

/* The renderer of shapes of the child has no thread left to give up, and keeps
 * the one it made for itself: valgrind finds none of it lost in the child of
 * the child. */
static Eina_Bool
_vg_nested_child_check(Vg_Canvas *vc)
{
   return _fork_check(_vg_child_check, vc) && _vg_child_check(vc);
}

static void
_vg_canvas_setup(Vg_Canvas *vc)
{
   vc->canvas = canvas_create(VG_SIZE, VG_SIZE);
   ck_assert_ptr_ne(vc->canvas, NULL);
   vc->vg = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, vc->canvas);
   efl_gfx_entity_size_set(vc->vg, EINA_SIZE2D(VG_SIZE, VG_SIZE));
   efl_gfx_entity_position_set(vc->vg, EINA_POSITION2D(0, 0));
   efl_gfx_entity_visible_set(vc->vg, EINA_TRUE);
   vc->shape = efl_add(EFL_CANVAS_VG_SHAPE_CLASS, vc->vg);
   efl_gfx_color_set(vc->shape, 255, 255, 255, 255);
   efl_canvas_vg_object_root_node_set(vc->vg, vc->shape);
   _vg_square_draw(vc, VG_SIZE, 255, 255, 255);
   ck_assert(_vg_pixel_is(vc, VG_SIZE - 4, VG_SIZE - 4, 0xffffffff));
}

static void
_vg_canvas_free(Vg_Canvas *vc)
{
   efl_del(vc->vg);
   canvas_destroy(vc->canvas);
}

/* A canvas draws a vector shape, which starts the threads of the software
 * renderer of shapes. The child draws another shape on that canvas. */
EFL_START_TEST(evas_test_fork_vg_threads)
{
   Vg_Canvas vc;
   Eina_Bool ok;

   _vg_canvas_setup(&vc);
   ok = _fork_check(_vg_child_check, &vc);
   _vg_canvas_free(&vc);
   ck_assert_msg(ok, "the child did not draw a vector shape");
}
EFL_END_TEST

/* The child of a canvas that drew a vector shape forks again: the child of
 * the child draws a shape on that canvas, and the child after it. */
EFL_START_TEST(evas_test_fork_vg_threads_nested)
{
   Vg_Canvas vc;
   Eina_Bool ok;

   _vg_canvas_setup(&vc);
   ok = _fork_check(_vg_nested_child_check, &vc);
   _vg_canvas_free(&vc);
   ck_assert_msg(ok, "the child of a child did not draw a vector shape, "
                 "or the child did not after it");
}
EFL_END_TEST

#endif

void
evas_test_fork(TCase *tc)
{
#ifndef _WIN32
   tcase_add_test(tc, evas_test_fork_vg_threads);
   tcase_add_test(tc, evas_test_fork_vg_threads_nested);
#else
   (void)tc;
#endif
}
