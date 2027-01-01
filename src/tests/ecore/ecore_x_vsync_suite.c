#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <dirent.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <semaphore.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <Ecore.h>
#include <Ecore_X.h>

#include <check.h>
#include "../efl_check.h"
#include "fake_drm.h"

/* The vsync of ecore_x on a card that is not there: ecore_x finds the
 * libdrm.so.2 this program is linked to, the fake one, already loaded, and
 * opens the card with the open() and stat() below, as the definitions of an
 * ELF executable come before those of libc. It needs an X server, a private
 * Xvfb, and the suite is skipped when that is not installed.
 *
 * ecore_x looks for a card once in a process: each test needs its own, so
 * this suite cannot run with CK_FORK=no. */

#define CARDS "/dev/dri/card"

/* with 64 bit file offsets, glibc's headers turn open() and stat() into
 * these, in the EFL and in the definitions below */
#ifdef __GLIBC__
# define REAL_OPEN "open64"
# define REAL_STAT "stat64"
#else
# define REAL_OPEN "open"
# define REAL_STAT "stat"
#endif

static int
_is_card(const char *path)
{
   return !strncmp(path, CARDS, strlen(CARDS));
}

static int
_real_open(const char *path, int flags, mode_t mode)
{
   static int (*real)(const char *path, int flags, ...) = NULL;

   if (!real) real = (int (*)(const char *, int, ...))dlsym(RTLD_NEXT, REAL_OPEN);
   return real(path, flags, mode);
}

int
open(const char *path, int flags, ...)
{
   mode_t mode = 0;
   va_list args;

   if (_is_card(path)) return fake_drm_card_open();
   if ((flags & O_CREAT) || ((flags & O_TMPFILE) == O_TMPFILE))
     {
        va_start(args, flags);
        mode = va_arg(args, mode_t);
        va_end(args);
     }
   return _real_open(path, flags, mode);
}

int
stat(const char *path, struct stat *st)
{
   static int (*real)(const char *path, struct stat *st) = NULL;

   if (_is_card(path))
     {
        memset(st, 0, sizeof(*st));
        return 0;
     }
   if (!real) real = (int (*)(const char *, struct stat *))dlsym(RTLD_NEXT, REAL_STAT);
   return real(path, st);
}

static void
_vsync_start(void)
{
   ck_assert_int_eq(ecore_x_init(NULL), 1);
   ck_assert(ecore_x_vsync_animator_tick_source_set(ecore_x_window_root_first_get()));
   ck_assert_int_eq(fake_drm_card_opens(), 1);
}

/* A display server that is switched away from has dropped master, and takes
 * it back when it is switched to: it cannot when a client has it. */
EFL_START_TEST(ecore_x_vsync_leaves_master_to_the_display_server)
{
   fake_drm_other_master_set(0);
   _vsync_start();
   ck_assert_int_eq(fake_drm_is_ours(), 0);
   ck_assert_int_gt(fake_drm_vblanks_asked(), 0);
   ecore_x_shutdown();
}
EFL_END_TEST

EFL_START_TEST(ecore_x_vsync_works_beside_a_master)
{
   fake_drm_other_master_set(1);
   _vsync_start();
   ck_assert_int_eq(fake_drm_is_ours(), 0);
   ck_assert_int_gt(fake_drm_vblanks_asked(), 0);
   ecore_x_shutdown();
}
EFL_END_TEST

/* by the name _drm_tick_core() gives its thread */
static Eina_Bool
_vsync_thread_exists(void)
{
   char path[64], name[32];
   struct dirent *entry;
   Eina_Bool found = EINA_FALSE;
   DIR *dir;
   FILE *f;

   dir = opendir("/proc/self/task");
   ck_assert_ptr_nonnull(dir);
   while ((!found) && (entry = readdir(dir)))
     {
        if (entry->d_name[0] == '.') continue;
        snprintf(path, sizeof(path), "/proc/self/task/%s/comm", entry->d_name);
        f = fopen(path, "r");
        if (!f) continue;
        if (fgets(name, sizeof(name), f))
          found = !strcmp(name, "Eanimator-vsync\n");
        fclose(f);
     }
   closedir(dir);
   return found;
}

/* a thread names itself once it runs, and leaves /proc some time after the
 * last thing it does */
static Eina_Bool
_vsync_thread_wait(Eina_Bool exists)
{
   int i;

   for (i = 0; (_vsync_thread_exists() != exists) && (i < 5000); i++)
     {
        usleep(1000);
     }
   return _vsync_thread_exists() == exists;
}

/* the main loop does not run here: only ecore_x_shutdown() can end the thread */
EFL_START_TEST(ecore_x_vsync_thread_ends_with_x)
{
   fake_drm_other_master_set(0);
   _vsync_start();
   ck_assert(_vsync_thread_wait(EINA_TRUE));
   ecore_x_shutdown();
   ck_assert(_vsync_thread_wait(EINA_FALSE));
}
EFL_END_TEST

/* set in the thread whose sem_post() calls are to be slow */
static __thread Eina_Bool _post_slowly = EINA_FALSE;
static int _posting = 0;
static int _slow_posts = 0;
static int _queue_frees = 0;
static int _queue_frees_while_posting = 0;

/* Eina wakes the reader of a queue with this. Holding the sender here lets the
 * vsync thread do all it does with a message before the send of it returns. */
int
sem_post(sem_t *sem)
{
   static int (*real)(sem_t *sem) = NULL;
   int ret, i;

   if (!real) real = (int (*)(sem_t *))dlsym(RTLD_NEXT, "sem_post");
   if (!_post_slowly) return real(sem);

   __atomic_store_n(&_posting, 1, __ATOMIC_SEQ_CST);
   ret = real(sem);
   /* the thread only leaves on the last message */
   for (i = 0; (i < 500) && _vsync_thread_exists(); i++)
     {
        usleep(1000);
     }
   _slow_posts++;
   __atomic_store_n(&_posting, 0, __ATOMIC_SEQ_CST);
   return ret;
}

void
eina_thread_queue_free(Eina_Thread_Queue *thq)
{
   static void (*real)(Eina_Thread_Queue *thq) = NULL;

   if (!real) real = (void (*)(Eina_Thread_Queue *))dlsym(RTLD_NEXT, "eina_thread_queue_free");
   __atomic_add_fetch(&_queue_frees, 1, __ATOMIC_SEQ_CST);
   if (__atomic_load_n(&_posting, __ATOMIC_SEQ_CST))
     __atomic_add_fetch(&_queue_frees_while_posting, 1, __ATOMIC_SEQ_CST);
   real(thq);
}

/* eina_thread_queue_free() is not to be called while the queue is sent on */
EFL_START_TEST(ecore_x_vsync_queue_outlives_its_sends)
{
   fake_drm_other_master_set(0);
   _vsync_start();
   ck_assert(_vsync_thread_wait(EINA_TRUE));
   _post_slowly = EINA_TRUE;
   ecore_x_shutdown();
   _post_slowly = EINA_FALSE;
   ck_assert(_vsync_thread_wait(EINA_FALSE));
   ck_assert_int_gt(_slow_posts, 0);
   ck_assert_int_gt(_queue_frees, 0);
   ck_assert_int_eq(_queue_frees_while_posting, 0);
}
EFL_END_TEST

static void
ecore_x_vsync_test_master(TCase *tc)
{
   tcase_add_test(tc, ecore_x_vsync_leaves_master_to_the_display_server);
   tcase_add_test(tc, ecore_x_vsync_works_beside_a_master);
}

static void
ecore_x_vsync_test_shutdown(TCase *tc)
{
   tcase_add_test(tc, ecore_x_vsync_thread_ends_with_x);
   tcase_add_test(tc, ecore_x_vsync_queue_outlives_its_sends);
}

static const Efl_Test_Case etc[] = {
  { "Master", ecore_x_vsync_test_master },
  { "Shutdown", ecore_x_vsync_test_shutdown },
  { NULL, NULL }
};

SUITE_INIT(ecore_x_vsync)
{
   ck_assert_int_eq(ecore_init(), 1);
}

SUITE_SHUTDOWN(ecore_x_vsync)
{
   ck_assert_int_eq(ecore_shutdown(), 0);
}

/* Xvfb writes the number of its display and then the newline with a second
 * write(), and exits when either fails: keep the pipe open up to the newline */
static void
_xvfb_display_read(int fd, char *buf, size_t size)
{
   size_t len = 0;
   ssize_t n;

   while ((len < (size - 1)) && (!memchr(buf, '\n', len)))
     {
        n = read(fd, buf + len, size - 1 - len);
        if (n <= 0) break;
        len += n;
     }
   buf[len] = 0;
}

/* returns once the server accepts connections. -1 when it does not start, and
 * 0 when it is not installed */
static pid_t
_xvfb_start(void)
{
   char display[16] = ":";
   char *end;
   int fds[2];
   pid_t pid;

   if (pipe(fds) < 0) return -1;
   pid = fork();
   if (pid == 0)
     {
        char fd[16];
        int null = open("/dev/null", O_WRONLY);

        prctl(PR_SET_PDEATHSIG, SIGKILL);
        close(fds[0]);
        dup2(null, 2);
        /* meson has the directory of the fake libdrm in there, and the server
         * needs the real one */
        unsetenv("LD_LIBRARY_PATH");
        snprintf(fd, sizeof(fd), "%i", fds[1]);
        execlp("Xvfb", "Xvfb", "-displayfd", fd, "-screen", "0", "640x480x24",
               "-nolisten", "tcp", "-noreset", (char *)NULL);
        if (write(fds[1], "!", 1) < 0) _exit(1);
        _exit(127);
     }
   close(fds[1]);
   if (pid > 0) _xvfb_display_read(fds[0], display + 1, sizeof(display) - 1);
   close(fds[0]);
   end = strchr(display, '\n');
   if (!end)
     {
        /* a server still there could be waited for without end */
        if (pid > 0)
          {
             kill(pid, SIGKILL);
             waitpid(pid, NULL, 0);
          }
        return (display[1] == '!') ? 0 : -1;
     }
   *end = 0;
   setenv("DISPLAY", display, 1);
   return pid;
}

int
main(int argc, char **argv)
{
   int failed_count;
   pid_t xvfb;

   if (!_efl_test_option_disp(argc, argv, etc))
     return 0;

#ifdef NEED_RUN_IN_TREE
   putenv("EFL_RUN_IN_TREE=1");
#endif
   /* the fake card has no driver to know */
   setenv("ECORE_VSYNC_DRM_ALL", "1", 1);
   unsetenv("ECORE_NO_VSYNC");
   unsetenv("ECORE_X_VSYNC_PRESENT");

   xvfb = _xvfb_start();
   if (xvfb < 0)
     {
        fprintf(stderr, "Xvfb does not start\n");
        return 255;
     }
   if (xvfb == 0)
     {
        printf("SKIP: no Xvfb to run on\n");
        return 77;
     }
   failed_count = _efl_suite_build_and_run(argc - 1, (const char **)argv + 1,
                                           "Ecore_X_Vsync", etc,
                                           SUITE_INIT_FN(ecore_x_vsync),
                                           SUITE_SHUTDOWN_FN(ecore_x_vsync));
   kill(xvfb, SIGTERM);
   waitpid(xvfb, NULL, 0);

   return (failed_count == 0) ? 0 : 255;
}
