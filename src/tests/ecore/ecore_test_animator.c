#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#define EFL_LOOP_PROTECTED

#include <math.h>
#ifndef _WIN32
# include <dirent.h>
# include <fcntl.h>
# include <signal.h>
# include <stdio.h>
# include <stdlib.h>
# include <string.h>
# include <time.h>
# include <unistd.h>
# include <sys/syscall.h>
# include <sys/wait.h>
#endif

#include <Ecore.h>

#include "ecore_suite.h"

static double prev = 0;
static Eina_Bool _anim_cb(void *data EINA_UNUSED, double pos)
{

  fail_if(prev > pos);
  prev = pos;

  if (EINA_DBL_EQ(pos, 1.0))
    ecore_main_loop_quit();

  return EINA_TRUE;
}

EFL_START_TEST(ecore_test_animators)
{
   Ecore_Animator *animator;
   double interval1 = 0.02;
   double interval2 = 0.01;

   ecore_animator_frametime_set(interval1);
   animator = ecore_animator_timeline_add(0.1, _anim_cb, &interval1);

   fail_if(!animator);

   ecore_main_loop_begin();

   ecore_animator_frametime_set(interval2);
   prev = 0;
   animator = ecore_animator_timeline_add(0.1, _anim_cb, &interval2);
   fail_if(!animator);

   ecore_main_loop_begin();

}
EFL_END_TEST

Eina_Bool test_pos(Ecore_Pos_Map posmap, double v1, double v2, double (*testmap)(double val, double v1, double v2))
{
  double pos;
  double res1;
  double res2;

  for (pos = 0.0; pos < 1.01; pos += 0.01) {
      res1 = ecore_animator_pos_map(pos, posmap, v1, v2);
      res2 = testmap(pos, v1, v2);

      if (fabs(res1-res2) > 0.005) {
          printf("(%f): %f != %f\n", pos, res1, res2);
          return EINA_FALSE;
      }
  }
  fail_if(!EINA_DBL_EQ(ecore_animator_pos_map(1.0, posmap, v1, v2), 1.0));

  return EINA_TRUE;
}

double _linear(double val, double v1 EINA_UNUSED, double v2 EINA_UNUSED)
{
  return val;
}

double _accel(double val, double v1 EINA_UNUSED, double v2 EINA_UNUSED)
{
  return 1 - sin(M_PI_2 + val * M_PI_2);
}

double _decel(double val, double v1 EINA_UNUSED, double v2 EINA_UNUSED)
{
  return  sin(val * M_PI_2);
}

double _sinusoidal(double val, double v1 EINA_UNUSED, double v2 EINA_UNUSED)
{
  return  (1 - cos(val * M_PI)) / 2;
}

EFL_START_TEST(ecore_test_pos_map)
{
  fail_if(!test_pos(ECORE_POS_MAP_LINEAR, 0, 0, _linear));
  fail_if(!test_pos(ECORE_POS_MAP_ACCELERATE, 0, 0, _accel));
  fail_if(!test_pos(ECORE_POS_MAP_DECELERATE, 0, 0, _decel));
  fail_if(!test_pos(ECORE_POS_MAP_SINUSOIDAL, 0, 0, _sinusoidal));
}
EFL_END_TEST

static void _animator_called_cb(void *data)
{
   Eina_Bool *called = data;

   *called = EINA_TRUE;
}

static Eina_Bool _animator_cb(void *data)
{
   Eina_Bool *called = data;

   *called = EINA_TRUE;
   return ECORE_CALLBACK_RENEW;
}

static Eina_Bool _switch_cb(void* data EINA_UNUSED)
{
   ecore_animator_custom_tick();
   return ECORE_CALLBACK_CANCEL;
}

static Eina_Bool _quit_cb(void* data EINA_UNUSED)
{
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

EFL_START_TEST(ecore_test_begin_end_tick)
{
   Ecore_Timer *timer1, *timer2;
   Ecore_Animator *animator;
   Eina_Bool is_animator_cb_called = EINA_FALSE;
   Eina_Bool is_begin_cb_called = EINA_FALSE;
   Eina_Bool is_end_cb_called = EINA_FALSE;

   ecore_animator_custom_source_tick_begin_callback_set(_animator_called_cb, &is_begin_cb_called);
   ecore_animator_custom_source_tick_end_callback_set(_animator_called_cb, &is_end_cb_called);

   animator = ecore_animator_add(_animator_cb, &is_animator_cb_called);
   fail_if(!animator);

   timer1 = ecore_timer_add(0.01, _switch_cb, NULL);
   fail_if(!timer1);

   timer2 = ecore_timer_add(0.03, _quit_cb, NULL);
   fail_if(!timer2);

   ecore_animator_source_set(ECORE_ANIMATOR_SOURCE_CUSTOM);
   ecore_main_loop_begin();
   ecore_animator_del(animator);

   fail_if(!is_begin_cb_called);
   fail_if(!is_end_cb_called);
   fail_if(!is_animator_cb_called);
}
EFL_END_TEST

#ifndef _WIN32
static int ticks = 0;

static Eina_Bool
_tick_count_cb(void *data EINA_UNUSED)
{
   ticks++;
   if (ticks >= 3) ecore_main_loop_quit();
   return EINA_TRUE;
}

static Eina_Bool
_tick_give_up_cb(void *data)
{
   Ecore_Timer **give_up = data;

   *give_up = NULL;
   ecore_main_loop_quit();
   return EINA_FALSE;
}

static int aligned_ticks = 0;

static Eina_Bool
_aligned_tick_cb(void *data)
{
   double ft = *(double *)data;
   double off = fmod(ecore_loop_time_get(), ft);

   if (((off < 0.000001) || ((ft - off) < 0.000001)) &&
       (ecore_loop_time_get() <= ecore_time_get()))
     aligned_ticks++;
   ticks++;
   if (ticks >= 10) ecore_main_loop_quit();
   return EINA_TRUE;
}

/* The time of 10 ticks, read by their animators: how many are a time of the
 * frame, not later than now. */
static int
_aligned_ticks_run(double loop_time_ahead)
{
   Ecore_Animator *animator;
   Ecore_Timer *give_up;
   double ft = 0.02;

   ecore_animator_source_set(ECORE_ANIMATOR_SOURCE_TIMER);
   ecore_animator_frametime_set(ft);
   ticks = 0;
   aligned_ticks = 0;
   animator = ecore_animator_add(_aligned_tick_cb, &ft);
   fail_if(!animator);
   give_up = ecore_timer_add(2.0, _tick_give_up_cb, &give_up);
   if (loop_time_ahead > 0.0)
     {
        efl_loop_time_set(efl_main_loop_get(), ecore_time_get() + loop_time_ahead);
        ck_assert(ecore_loop_time_get() > ecore_time_get());
     }
   ecore_main_loop_begin();
   if (give_up) ecore_timer_del(give_up);
   ecore_animator_del(animator);
   ck_assert_int_eq(ticks, 10);
   return aligned_ticks;
}

/* The loop wakes later than the time of a tick. Nothing reads the loop time
 * before the tick is handled, so the animators get the time of the tick. */
EFL_START_TEST(ecore_test_animator_tick_time)
{
   ck_assert_int_ge(_aligned_ticks_run(0.0), 8);
}
EFL_END_TEST

/* A loop time ahead of the clock, set and then read: the ticks take it back,
 * instead of being refused until the clock gets there. */
EFL_START_TEST(ecore_test_animator_tick_time_ahead)
{
   ck_assert_int_ge(_aligned_ticks_run(0.5), 8);
}
EFL_END_TEST

static double loop_time_seen = 0.0;
static int late_ticks = -1;

static Eina_Bool
_late_tick_cb(void *data EINA_UNUSED)
{
   ck_assert(ecore_loop_time_get() >= loop_time_seen);
   /* a late tick gives the time that was read, a new one a later time */
   if (!late_ticks)
     ck_assert_msg(ecore_loop_time_get() <= loop_time_seen,
                   "no tick was late: the tick thread did not run");
   loop_time_seen = ecore_loop_time_get();
   if (late_ticks >= 0) late_ticks++;
   if (late_ticks >= 3) ecore_main_loop_quit();
   return EINA_TRUE;
}

/* Busy past the next ticks, then the loop time advances and is read, as when
 * an animation starts. The ticks that waited are for earlier times, and the
 * loop wakes once more before it handles them. */
static Eina_Bool
_busy_loop_cb(void *data EINA_UNUSED)
{
   usleep(100000);
   ecore_loop_time_set(ecore_time_get());
   loop_time_seen = ecore_loop_time_get();
   late_ticks = 0;
   return EINA_FALSE;
}

EFL_START_TEST(ecore_test_animator_late_tick)
{
   Ecore_Animator *animator;
   Ecore_Timer *give_up;

   ecore_animator_source_set(ECORE_ANIMATOR_SOURCE_TIMER);
   ecore_animator_frametime_set(0.02);
   animator = ecore_animator_add(_late_tick_cb, NULL);
   fail_if(!animator);
   fail_if(!ecore_timer_add(0.05, _busy_loop_cb, NULL));
   give_up = ecore_timer_add(2.0, _tick_give_up_cb, &give_up);
   ecore_main_loop_begin();
   if (give_up) ecore_timer_del(give_up);
   ecore_animator_del(animator);
   fail_if(late_ticks < 3);
}
EFL_END_TEST

static void
_child_exit(int result_fd, char result)
{
   if (write(result_fd, &result, 1) != 1) _exit(1);
   _exit(0);
}

/* What the child told on result_fd once it exited, or -1. The child does
 * not tell it through its exit code, as under valgrind --leak-check=full
 * that code also counts the memory of the parent's threads, which the
 * child does not have. */
static int
_child_result(int status, int result_fd)
{
   char result;

   if (!WIFEXITED(status)) return -1;
   if (read(result_fd, &result, 1) != 1) return -1;
   return result;
}

/* The child of a fork shuts ecore down: the thread that ticks the animators
 * of its parent must keep ticking. */
EFL_START_TEST(ecore_test_animator_fork)
{
   Ecore_Animator *animator;
   Ecore_Timer *give_up;
   int result_pipe[2];
   pid_t child;
   int status = -1;

   ecore_animator_source_set(ECORE_ANIMATOR_SOURCE_TIMER);
   ticks = 0;
   animator = ecore_animator_add(_tick_count_cb, NULL);
   fail_if(!animator);
   give_up = ecore_timer_add(2.0, _tick_give_up_cb, &give_up);
   ecore_main_loop_begin();
   if (give_up) ecore_timer_del(give_up);
   fail_if(ticks < 3);

   fail_if(pipe(result_pipe));
   child = fork();
   fail_if(child < 0);
   if (child == 0)
     {
        ecore_fork_reset();
        while (ecore_shutdown() > 0) {}
        _child_exit(result_pipe[1], 0);
     }
   close(result_pipe[1]);
   fail_if(waitpid(child, &status, 0) != child);
   fail_if(_child_result(status, result_pipe[0]));
   close(result_pipe[0]);

   ticks = 0;
   give_up = ecore_timer_add(2.0, _tick_give_up_cb, &give_up);
   ecore_main_loop_begin();
   if (give_up) ecore_timer_del(give_up);
   ecore_animator_del(animator);
   fail_if(ticks < 3);
}
EFL_END_TEST

# ifdef __linux__
/* The tick thread is found and held through /proc and tgkill. */
static volatile sig_atomic_t _tick_thread_held = 0;

static void
_tick_thread_hold(int sig EINA_UNUSED)
{
   struct timespec rest = { 1, 0 };

   _tick_thread_held = 1;
   while (nanosleep(&rest, &rest) == -1)
     {
     }
}

static pid_t
_tick_thread_find(void)
{
   DIR *dir;
   struct dirent *de;
   pid_t tid = 0;

   dir = opendir("/proc/self/task");
   if (!dir) return 0;
   while ((!tid) && (de = readdir(dir)))
     {
        char path[64], comm[32] = "";
        FILE *f;

        if (de->d_name[0] == '.') continue;
        snprintf(path, sizeof(path), "/proc/self/task/%.20s/comm", de->d_name);
        f = fopen(path, "r");
        if (!f) continue;
        if (fgets(comm, sizeof(comm), f) && !strcmp(comm, "Eanimator-timer\n"))
          tid = atoi(de->d_name);
        fclose(f);
     }
   closedir(dir);
   return tid;
}
# endif

static Eina_Bool
_ticks_run(double give_up_after)
{
   Ecore_Animator *animator;
   Ecore_Timer *give_up;

   ecore_animator_source_set(ECORE_ANIMATOR_SOURCE_TIMER);
   ticks = 0;
   animator = ecore_animator_add(_tick_count_cb, NULL);
   give_up = ecore_timer_add(give_up_after, _tick_give_up_cb, &give_up);
   ecore_main_loop_begin();
   if (give_up) ecore_timer_del(give_up);
   ecore_animator_del(animator);
   return ticks >= 3;
}

# ifdef __linux__
static int
_tick_thread_late_child(void)
{
   struct sigaction sa;
   pid_t tid;
   int i;

   ecore_fork_reset();
   ecore_animator_frametime_set(1.0 / 60.0);
   if (!_ticks_run(2.0)) return 1;
   tid = _tick_thread_find();
   if (tid <= 0) return 2;

   memset(&sa, 0, sizeof(sa));
   sa.sa_handler = _tick_thread_hold;
   sigemptyset(&sa.sa_mask);
   sigaction(SIGRTMIN, &sa, NULL);
   if (syscall(SYS_tgkill, getpid(), tid, SIGRTMIN)) return 3;
   for (i = 0; (i < 1000) && (!_tick_thread_held); i++)
     {
        usleep(1000);
     }
   if (!_tick_thread_held) return 3;

   while (ecore_shutdown() > 0) {}
   ecore_init();
   if (!_ticks_run(3.0)) return 4;
   ecore_shutdown();
   return 0;
}
# endif

/* A child that shuts ecore down without its fork reset neither waits for the
 * tick thread of its parent, which it does not have, nor tells it to quit. */
EFL_START_TEST(ecore_test_animator_fork_no_reset)
{
   int result_pipe[2];
   pid_t child;
   int status = -1;
   int i;

   fail_if(!_ticks_run(2.0));
   fail_if(pipe(result_pipe));
   child = fork();
   fail_if(child < 0);
   if (child == 0)
     {
        while (ecore_shutdown() > 0) {}
        _child_exit(result_pipe[1], 0);
     }
   close(result_pipe[1]);
   for (i = 0; (i < 1000) && (waitpid(child, &status, WNOHANG) == 0); i++)
     {
        usleep(10000);
     }
   if (i == 1000)
     {
        kill(child, SIGKILL);
        waitpid(child, &status, 0);
        ck_abort_msg("the child did not end its ecore_shutdown() in 10 s");
     }
   ck_assert_msg(!_child_result(status, result_pipe[0]),
                 "child failed (status %x)", status);
   close(result_pipe[0]);
   fail_if(!_ticks_run(2.0));
}
EFL_END_TEST

# ifdef __linux__
/* The tick thread did not end while ecore shut down: the next ecore_init()
 * gets a thread that ticks its animators all the same. */
EFL_START_TEST(ecore_test_animator_tick_thread_late)
{
   int result_pipe[2];
   pid_t child;
   int status = -1;
   int result;

   fail_if(pipe(result_pipe));
   child = fork();
   fail_if(child < 0);
   if (child == 0) _child_exit(result_pipe[1], _tick_thread_late_child());
   close(result_pipe[1]);
   fail_if(waitpid(child, &status, 0) != child);
   result = _child_result(status, result_pipe[0]);
   close(result_pipe[0]);
   ck_assert_msg(!result, "child failed (status %x, result %d)", status, result);
}
EFL_END_TEST
# endif
#endif

#ifndef _WIN32
#define FORK_TICKS 10

static int _fork_ticks = 0;
static int _fork_verdict_fd = -1;

static void
_fork_child_verdict(Eina_Bool ok)
{
   efl_test_fork_verdict_write(_fork_verdict_fd, ok);
}

static Eina_Bool
_fork_tick_cb(void *data EINA_UNUSED)
{
   _fork_ticks++;
   if (_fork_verdict_fd >= 0)
     {
        if (_fork_ticks >= FORK_TICKS) _fork_child_verdict(EINA_TRUE);
     }
   else if (_fork_ticks >= 3) ecore_main_loop_quit();
   return EINA_TRUE;
}

static Eina_Bool
_fork_child_gave_up_cb(void *data EINA_UNUSED)
{
   _fork_child_verdict(EINA_FALSE);
   return EINA_FALSE;
}

/* The animator of a parent that ticks stays registered in the child of a
 * fork, and goes on ticking there, as it does in the parent: the thread that
 * ticks it is not in the child, which makes it anew.
 *
 * The tick thread runs at the fork, which a process forked from an idle state
 * allows here: ecore_fork_reset() makes anew every lock that it can hold. */
EFL_START_TEST(ecore_test_animator_fork_ticking)
{
   Ecore_Animator *animator;
   Ecore_Timer *give_up;
   Eina_Bool ok;
   int result_pipe[2];
   pid_t child;

   ecore_animator_source_set(ECORE_ANIMATOR_SOURCE_TIMER);
   _fork_ticks = 0;
   _fork_verdict_fd = -1;
   animator = ecore_animator_add(_fork_tick_cb, NULL);
   fail_if(!animator);
   give_up = ecore_timer_add(2.0, _tick_give_up_cb, &give_up);
   ecore_main_loop_begin();
   if (give_up) ecore_timer_del(give_up);
   fail_if(_fork_ticks < 3);

   fail_if(pipe(result_pipe));
   fcntl(result_pipe[0], F_SETFL, O_NONBLOCK);
   child = fork();
   fail_if(child < 0);
   if (child == 0)
     {
        ecore_fork_reset();
        close(result_pipe[0]);
        _fork_verdict_fd = result_pipe[1];
        _fork_ticks = 0;
        ecore_timer_add(2.0, _fork_child_gave_up_cb, NULL);
        ecore_main_loop_begin();
        _exit(1);
     }
   close(result_pipe[1]);
   ok = efl_test_fork_verdict_read(result_pipe[0]);
   close(result_pipe[0]);
   if (!ok) kill(child, SIGKILL);
   fail_if(waitpid(child, NULL, 0) != child);
   ck_assert_msg(ok, "the animator of the child did not tick %d times",
                 FORK_TICKS);

   _fork_ticks = 0;
   give_up = ecore_timer_add(2.0, _tick_give_up_cb, &give_up);
   ecore_main_loop_begin();
   if (give_up) ecore_timer_del(give_up);
   ecore_animator_del(animator);
   fail_if(_fork_ticks < 3);
}
EFL_END_TEST
#endif

void ecore_test_animator(TCase *tc)
{
  tcase_add_test(tc, ecore_test_animators);
  tcase_add_test(tc, ecore_test_pos_map);
  tcase_add_test(tc, ecore_test_begin_end_tick);
#ifndef _WIN32
  tcase_add_test(tc, ecore_test_animator_late_tick);
  tcase_add_test(tc, ecore_test_animator_tick_time);
  tcase_add_test(tc, ecore_test_animator_tick_time_ahead);
  tcase_add_test(tc, ecore_test_animator_fork);
# ifdef __linux__
  tcase_add_test(tc, ecore_test_animator_tick_thread_late);
# endif
  tcase_add_test(tc, ecore_test_animator_fork_no_reset);
  tcase_add_test(tc, ecore_test_animator_fork_ticking);
#endif
}
