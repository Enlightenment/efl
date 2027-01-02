#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <stdio.h>
#include <string.h>
#include <unistd.h>
#ifdef HAVE_MALLINFO2
# include <malloc.h>
#endif
#ifndef _WIN32
# include <signal.h>
# include <fcntl.h>
# include <sys/resource.h>
# include <sys/select.h>
# include <sys/wait.h>
# include <pthread.h>
# ifdef __linux__
#  include <dirent.h>
#  include <sys/syscall.h>
# endif
#endif

#ifdef __GLIBC__
# include <dlfcn.h>
# include <malloc.h>
#endif

#include <Eina.h>
#include <Ecore.h>

#include "ecore_suite.h"
#include "ecore_private.h"
#include "ecore_internal.h"
#include "ecore_test_pipe.h"

#define ECORE_EVENT_CUSTOM_1 1
#define ECORE_EVENT_CUSTOM_2 2

static Eina_Bool
_quit_cb(void *data)
{
   Eina_Bool *val = data;
   if (val) *val = EINA_TRUE;
   ecore_main_loop_quit();
   return EINA_FALSE;
}

EFL_START_TEST(ecore_test_ecore_init)
{
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_main_loop)
{
   Eina_Bool did = EINA_FALSE;
   Ecore_Timer *timer;

   timer = ecore_timer_add(0.0, _quit_cb, &did);
   fail_if(timer == NULL);

   /* ensure that this does not auto-cancel main loop */
   ecore_main_loop_quit();
   ecore_main_loop_begin();

   fail_if(did == EINA_FALSE);
}
EFL_END_TEST

#ifndef _WIN32
typedef struct _Exe_Exit Exe_Exit;
struct _Exe_Exit
{
   Ecore_Exe *exe;
   pid_t pid;
   Eina_Bool seen;
};

static Eina_Bool
_exe_exit_cb(void *data, int type EINA_UNUSED, void *event)
{
   Ecore_Exe_Event_Del *e = event;
   Exe_Exit *ex = data;

   if (e->pid != ex->pid) return ECORE_CALLBACK_PASS_ON;
   ex->exe = e->exe;
   ex->seen = EINA_TRUE;
   return ECORE_CALLBACK_DONE;
}

/* An exe with a pipe, reaped by the loop, whose exit event is still held back
 * for its last words. NULL when the event could not be caught in that state. */
static Ecore_Exe *
_exe_reaped_run(Exe_Exit *ex)
{
   Ecore_Exe *exe;
   int try, i;

   for (try = 0; try < 20; try++)
     {
        exe = ecore_exe_pipe_run("true", ECORE_EXE_PIPE_READ, NULL);
        ck_assert_ptr_ne(exe, NULL);
        ex->pid = ecore_exe_pid_get(exe);
        ex->seen = EINA_FALSE;
        /* a zombie can still be signalled, a reaped child cannot */
        for (i = 0; (i < 5000) && !ex->seen && !kill(ex->pid, 0); i++)
          {
             usleep(1000);
             ecore_main_loop_iterate();
          }
        ck_assert_int_lt(i, 5000);
        if (!ex->seen) return exe;
     }
   return NULL;
}

EFL_START_TEST(ecore_test_ecore_exe_freed_before_exit_event)
{
   Exe_Exit ex = { NULL, 0, EINA_FALSE };
   Ecore_Event_Handler *h;
   Ecore_Exe *exe;
   int i;

   h = ecore_event_handler_add(ECORE_EXE_EVENT_DEL, _exe_exit_cb, &ex);
   exe = _exe_reaped_run(&ex);
   ck_assert_ptr_ne(exe, NULL);
   ecore_exe_free(exe);
   for (i = 0; (i < 5000) && !ex.seen; i++)
     {
        usleep(1000);
        ecore_main_loop_iterate();
     }
   ck_assert(ex.seen);
   ck_assert_ptr_eq(ex.exe, NULL);
   ecore_event_handler_del(h);
}
EFL_END_TEST

#ifdef HAVE_MALLINFO2
static void
_exe_kill_churn(Exe_Exit *ex, int count)
{
   Ecore_Exe *exe;
   int i;

   for (i = 0; i < count; i++)
     {
        exe = _exe_reaped_run(ex);
        ck_assert_ptr_ne(exe, NULL);
        ecore_exe_kill(exe);
        ecore_exe_free(exe);
        ecore_main_loop_iterate();
     }
}
#endif

/* A kill in that time deletes the timer that holds the exit event, which is
 * to go with it. */
EFL_START_TEST(ecore_test_ecore_exe_killed_before_exit_event)
{
#ifdef HAVE_MALLINFO2
   Exe_Exit ex = { NULL, 0, EINA_FALSE };
   size_t before, after;

   /* the first rounds fill the caches of eo */
   _exe_kill_churn(&ex, 100);
   eina_freeq_clear(eina_freeq_main_get());
   before = mallinfo2().uordblks;
   _exe_kill_churn(&ex, 100);
   eina_freeq_clear(eina_freeq_main_get());
   after = mallinfo2().uordblks;
   /* one event lost per round is more than 16 kilobytes */
   ck_assert_msg(after < before + 8 * 1024, "the heap grew by %zd bytes",
                 (ssize_t)(after - before));
#endif
}
EFL_END_TEST
#endif

static Eina_Bool
_exe_ended_cb(void *data, int type EINA_UNUSED, void *event)
{
   Ecore_Exe **exe = data;
   Ecore_Exe_Event_Del *ev = event;

   if (ev->exe != *exe) return ECORE_CALLBACK_PASS_ON;
   *exe = NULL;
   ecore_main_loop_quit();
   return ECORE_CALLBACK_DONE;
}

/* A program without a window, which waits for its input, ends when it is
 * asked to, and its end is reported. */
static void
_exe_end_check(void (*end)(Ecore_Exe *exe))
{
#ifdef _WIN32
   const char *cmd = "cmd.exe";
#else
   const char *cmd = "cat";
#endif
   Ecore_Event_Handler *h;
   Ecore_Exe *exe;

   h = ecore_event_handler_add(ECORE_EXE_EVENT_DEL, _exe_ended_cb, &exe);
   exe = ecore_exe_pipe_run(cmd, ECORE_EXE_PIPE_WRITE, NULL);
   ck_assert_ptr_ne(exe, NULL);
   end(exe);
   ecore_main_loop_begin();
   ck_assert_ptr_eq(exe, NULL);
   ecore_event_handler_del(h);
}

EFL_START_TEST(ecore_test_ecore_exe_kill)
{
   _exe_end_check(ecore_exe_kill);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_exe_terminate)
{
   _exe_end_check(ecore_exe_terminate);
}
EFL_END_TEST

// Disabled tests: inner main loops are not supposed to work!
#if 0
static Eina_Bool _timer3(void *data EINA_UNUSED)
{
   /* timer 3, do nothing */
   return EINA_FALSE;
}

static Eina_Bool _timer2(void *data EINA_UNUSED)
{
   /* timer 2, quit inner mainloop */
   ecore_main_loop_quit();
   return EINA_FALSE;
}

static Eina_Bool _timer1(void *data)
{
   /* timer 1, begin inner mainloop */
   int *times = data;
   (*times)++;

   ecore_timer_add(0.3, _timer2, NULL);
   ecore_timer_add(0.1, _timer3, NULL);
   ecore_main_loop_begin();

   ecore_main_loop_quit();

   return EINA_FALSE;
}

EFL_START_TEST(ecore_test_ecore_main_loop_timer_inner)
{
   Ecore_Timer *timer;
   int times = 0;

   timer = ecore_timer_add(1.0, _timer1, &times);
   fail_if(timer == NULL);

   /* BEGIN: outer mainloop */
   ecore_main_loop_begin();
   /*END: outer mainloop */

   fail_if(times != 1);
}
EFL_END_TEST
#endif

static Eina_Bool
_fd_handler_cb(void *data, Ecore_Fd_Handler *handler EINA_UNUSED)
{
   /* FIXME: why setting val if it is overwritten just after and what is its purpose ??? */
   Eina_Bool *val = data;

   *val = EINA_TRUE;
   ecore_main_loop_quit();
   return EINA_FALSE;
}

EFL_START_TEST(ecore_test_ecore_main_loop_fd_handler)
{
   Eina_Bool did = EINA_FALSE;
   Ecore_Fd_Handler *fd_handler;
   int comm[2];
   int ret;

   ret = pipe(comm);
   fail_if(ret != 0);

   fd_handler = ecore_main_fd_handler_add
     (comm[0], ECORE_FD_READ, _fd_handler_cb, &did, NULL, NULL);
   fail_if(fd_handler == NULL);

   ret = pipe_write(comm[1], &did, 1);
   fail_if(ret != 1);

   ecore_main_loop_begin();

   pipe_close(comm[0]);
   pipe_close(comm[1]);

   fail_if(did == EINA_FALSE);

}
EFL_END_TEST

typedef struct
{
   int reads;
   int bytes;
   Eina_Bool ended;
   Eina_Bool timed_out;
} Fd_Level;

static Eina_Bool
_fd_level_timeout_cb(void *data)
{
   Fd_Level *level = data;

   level->timed_out = EINA_TRUE;
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

static Eina_Bool
_fd_level_read_one_cb(void *data, Ecore_Fd_Handler *handler)
{
   Fd_Level *level = data;
   char c;
   int ret;

   level->reads++;
   ret = pipe_read(ecore_main_fd_handler_fd_get(handler), &c, 1);
   if (ret != 0)
     {
        if (ret > 0) level->bytes += ret;
        return ECORE_CALLBACK_RENEW;
     }
   level->ended = EINA_TRUE;
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

// What a handler leaves unread, and the end of the stream after it, keep the
// fd readable. All of it is there before the loop first waits.
EFL_START_TEST(ecore_test_ecore_main_loop_fd_handler_read_to_end)
{
   Fd_Level level = { 0 };
   Ecore_Timer *timeout;
   int comm[2];

   fail_if(pipe(comm) != 0);
   fail_if(pipe_write(comm[1], "abc", 3) != 3);
   pipe_close(comm[1]);
   fail_if(!ecore_main_fd_handler_add(comm[0], ECORE_FD_READ,
                                      _fd_level_read_one_cb, &level, NULL, NULL));
   timeout = ecore_timer_add(2.0, _fd_level_timeout_cb, &level);

   ecore_main_loop_begin();

   ck_assert(!level.timed_out);
   ecore_timer_del(timeout);
   ck_assert_int_eq(level.bytes, 3);
   ck_assert(level.ended);
   ck_assert_int_eq(level.reads, 4);
   pipe_close(comm[0]);
}
EFL_END_TEST

static Eina_Bool
_fd_level_close_cb(void *data)
{
   int *fd = data;

   pipe_close(*fd);
   return ECORE_CALLBACK_CANCEL;
}

// The writer goes away while the loop waits.
EFL_START_TEST(ecore_test_ecore_main_loop_fd_handler_end_wakes)
{
   Fd_Level level = { 0 };
   Ecore_Timer *timeout;
   int comm[2];

   fail_if(pipe(comm) != 0);
   fail_if(!ecore_main_fd_handler_add(comm[0], ECORE_FD_READ,
                                      _fd_level_read_one_cb, &level, NULL, NULL));
   ecore_timer_add(0.05, _fd_level_close_cb, &comm[1]);
   timeout = ecore_timer_add(2.0, _fd_level_timeout_cb, &level);

   ecore_main_loop_begin();

   ck_assert(!level.timed_out);
   ecore_timer_del(timeout);
   ck_assert(level.ended);
   ck_assert_int_eq(level.reads, 1);
   pipe_close(comm[0]);
}
EFL_END_TEST

static Eina_Bool
_fd_level_count_cb(void *data, Ecore_Fd_Handler *handler EINA_UNUSED)
{
   int *calls = data;

   (*calls)++;
   return ECORE_CALLBACK_RENEW;
}

// An fd that is always ready does not hide the others.
EFL_START_TEST(ecore_test_ecore_main_loop_fd_handler_all_ready)
{
   Ecore_Fd_Handler *handlers[2];
   int calls[2] = { 0, 0 };
   int comm[2][2];
   int i;

   for (i = 0; i < 2; i++)
     {
        fail_if(pipe(comm[i]) != 0);
        fail_if(pipe_write(comm[i][1], "a", 1) != 1);
        handlers[i] = ecore_main_fd_handler_add(comm[i][0], ECORE_FD_READ,
                                                _fd_level_count_cb, &calls[i],
                                                NULL, NULL);
        fail_if(!handlers[i]);
     }

   for (i = 0; i < 10; i++)
     ecore_main_loop_iterate();

   ck_assert_int_gt(calls[0], 1);
   ck_assert_int_gt(calls[1], 1);
   for (i = 0; i < 2; i++)
     {
        ecore_main_fd_handler_del(handlers[i]);
        pipe_close(comm[i][0]);
        pipe_close(comm[i][1]);
     }
}
EFL_END_TEST

#ifdef _WIN32
typedef struct
{
   Ecore_Win32_Handler *handler;
   HANDLE event;
   int calls;
} Win32_Rearm;

static Eina_Bool
_win32_handler_rearm_cb(void *data, Ecore_Win32_Handler *handler EINA_UNUSED)
{
   Win32_Rearm *rearm = data;

   if (++rearm->calls > 10) return ECORE_CALLBACK_CANCEL;
   rearm->handler = ecore_main_win32_handler_add(rearm->event, _win32_handler_rearm_cb, rearm);
   return ECORE_CALLBACK_CANCEL;
}

// A handler that waits again for the same handle is called at the next
// iteration, if at all.
EFL_START_TEST(ecore_test_ecore_main_loop_win32_handler_rearm)
{
   Win32_Rearm rearm = { NULL, NULL, 0 };

   rearm.event = CreateEvent(NULL, TRUE, TRUE, NULL);
   rearm.handler = ecore_main_win32_handler_add(rearm.event, _win32_handler_rearm_cb, &rearm);
   while (rearm.calls == 0) ecore_main_loop_iterate();
   ck_assert_int_eq(rearm.calls, 1);

   ecore_main_win32_handler_del(rearm.handler);
   CloseHandle(rearm.event);
}
EFL_END_TEST

static Eina_Bool
_win32_accept_cb(void *data, Ecore_Fd_Handler *handler)
{
   SOCKET *accepted = data;

   *accepted = accept(ecore_main_fd_handler_fd_get(handler), NULL, NULL);
   ck_assert_msg(*accepted != INVALID_SOCKET, "accept() failed: %d", WSAGetLastError());
   return ECORE_CALLBACK_RENEW;
}

// The handler of a listening socket can accept the connection it is called for.
EFL_START_TEST(ecore_test_ecore_main_loop_win32_fd_handler_accept)
{
   Ecore_Fd_Handler *handler;
   struct sockaddr_in addr = { 0 };
   int addrlen = sizeof(addr);
   SOCKET server, client, accepted = INVALID_SOCKET;

   addr.sin_family = AF_INET;
   addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
   server = socket(AF_INET, SOCK_STREAM, 0);
   fail_if(server == INVALID_SOCKET);
   fail_if(bind(server, (struct sockaddr *)&addr, addrlen) != 0);
   fail_if(listen(server, 1) != 0);
   fail_if(getsockname(server, (struct sockaddr *)&addr, &addrlen) != 0);
   handler = ecore_main_fd_handler_add(server, ECORE_FD_READ,
                                       _win32_accept_cb, &accepted, NULL, NULL);
   fail_if(!handler);

   client = socket(AF_INET, SOCK_STREAM, 0);
   fail_if(client == INVALID_SOCKET);
   fail_if(connect(client, (struct sockaddr *)&addr, addrlen) != 0);
   while (accepted == INVALID_SOCKET) ecore_main_loop_iterate();

   ecore_main_fd_handler_del(handler);
   closesocket(accepted);
   closesocket(client);
   closesocket(server);
}
EFL_END_TEST
#endif

#ifndef _WIN32
// An fd above the 1024 bits of a system fd_set. Raises the soft limit if it
// has to, and gives -1 when the process cannot hold such an fd: the tests that
// need one fail then, as there is no other way to reach the bug.
#define HIGH_FD 1500

static int
_high_fd(int fd)
{
   struct rlimit rl;
   int high;

   if (getrlimit(RLIMIT_NOFILE, &rl) != 0) return -1;
   if (rl.rlim_cur < HIGH_FD + 64)
     {
        if ((rl.rlim_max != RLIM_INFINITY) && (rl.rlim_max < HIGH_FD + 64))
          return -1;
        rl.rlim_cur = HIGH_FD + 64;
        if (setrlimit(RLIMIT_NOFILE, &rl) != 0) return -1;
     }
   high = fcntl(fd, F_DUPFD, HIGH_FD);
   if (high >= 0) close(fd);
   return high;
}

static Eina_Bool
_high_timeout_cb(void *data EINA_UNUSED)
{
   ecore_main_loop_quit();
   return EINA_FALSE;
}

static Eina_Bool
_high_fd_cb(void *data, Ecore_Fd_Handler *handler EINA_UNUSED)
{
   int *count = data;

   (*count)++;
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

// The pipe is taken by epoll on Linux.
EFL_START_TEST(ecore_test_ecore_main_loop_fd_handler_high_pipe)
{
   Ecore_Fd_Handler *fdh;
   Ecore_Timer *timer;
   int comm[2];
   int count = 0;

   ck_assert_int_eq(pipe(comm), 0);
   comm[0] = _high_fd(comm[0]);
   ck_assert_msg(comm[0] >= HIGH_FD, "RLIMIT_NOFILE does not allow an fd of %i", HIGH_FD);

   fdh = ecore_main_fd_handler_add(comm[0], ECORE_FD_READ,
                                   _high_fd_cb, &count, NULL, NULL);
   ck_assert_ptr_ne(fdh, NULL);
   timer = ecore_timer_add(2.0, _high_timeout_cb, NULL);
   ck_assert_int_eq(write(comm[1], "x", 1), 1);

   ecore_main_loop_begin();

   ecore_timer_del(timer);
   close(comm[0]);
   close(comm[1]);
   ck_assert_int_eq(count, 1);
}
EFL_END_TEST

// A regular file cannot be polled by epoll, so it goes through select(), and
// so does the epoll fd itself, the bit of which must not overflow the set.
EFL_START_TEST(ecore_test_ecore_main_loop_fd_handler_high_file)
{
   Ecore_Fd_Handler *fdh;
   Ecore_Timer *timer;
   char path[] = "/tmp/ecore_high_fd_XXXXXX";
   int fd, count = 0;

   fd = mkstemp(path);
   ck_assert_int_ge(fd, 0);
   unlink(path);
   fd = _high_fd(fd);
   ck_assert_msg(fd >= HIGH_FD, "RLIMIT_NOFILE does not allow an fd of %i", HIGH_FD);

   // A regular file is always readable.
   fdh = ecore_main_fd_handler_file_add(fd, ECORE_FD_READ,
                                        _high_fd_cb, &count, NULL, NULL);
   ck_assert_ptr_ne(fdh, NULL);
   timer = ecore_timer_add(2.0, _high_timeout_cb, NULL);

   ecore_main_loop_begin();

   ecore_timer_del(timer);
   close(fd);
   ck_assert_int_eq(count, 1);
}
EFL_END_TEST

static int _hook_nfds = 0;
static int _hook_fd = -1;
static int _hook_seen = 0;
static int _hook_bad = 0;

static int
_hook_bit(const fd_set *set, int fd)
{
   const fd_mask *m = (const fd_mask *)set;

   return !!(m[fd / NFDBITS] & (fd_mask)(1UL << (fd % NFDBITS)));
}

static int
_high_select(int nfds, fd_set *r, fd_set *w, fd_set *e, struct timeval *t)
{
   const fd_mask *mw = (const fd_mask *)w, *me = (const fd_mask *)e;
   int i, words = (nfds + NFDBITS - 1) / NFDBITS;

   if (nfds > _hook_nfds) _hook_nfds = nfds;
   // The fd is wanted for reading, in a set that is as wide as nfds says. Not
   // one bit anywhere in the write and error sets: an fd past the end of a
   // narrow set lands in whatever follows it.
   if ((nfds > _hook_fd) && _hook_bit(r, _hook_fd)) _hook_seen++;
   for (i = 0; i < words; i++)
     {
        if (mw[i] || me[i]) _hook_bad++;
     }
   return select(nfds, r, w, e, t);
}

// The select hook is given sets that hold every fd that was asked for.
EFL_START_TEST(ecore_test_ecore_main_loop_fd_handler_high_hook)
{
   Ecore_Select_Function old;
   Ecore_Fd_Handler *fdh;
   Ecore_Timer *timer;
   char path[] = "/tmp/ecore_high_fd_XXXXXX";
   int fd, count = 0;

   fd = mkstemp(path);
   ck_assert_int_ge(fd, 0);
   unlink(path);
   fd = _high_fd(fd);
   ck_assert_msg(fd >= HIGH_FD, "RLIMIT_NOFILE does not allow an fd of %i", HIGH_FD);

   old = ecore_main_loop_select_func_get();
   _hook_nfds = 0;
   _hook_fd = fd;
   _hook_seen = 0;
   _hook_bad = 0;
   ecore_main_loop_select_func_set(_high_select);
   fdh = ecore_main_fd_handler_file_add(fd, ECORE_FD_READ,
                                        _high_fd_cb, &count, NULL, NULL);
   ck_assert_ptr_ne(fdh, NULL);
   timer = ecore_timer_add(2.0, _high_timeout_cb, NULL);

   ecore_main_loop_begin();

   ecore_main_loop_select_func_set(old);
   ecore_timer_del(timer);
   close(fd);
   ck_assert_int_gt(_hook_nfds, fd);
   ck_assert_int_gt(_hook_seen, 0);
   ck_assert_int_eq(_hook_bad, 0);
   ck_assert_int_eq(count, 1);
}
EFL_END_TEST
#endif

EFL_START_TEST(ecore_test_ecore_main_loop_fd_handler_valid_flags)
{
   Ecore_Fd_Handler *fd_handler;
   int comm[2];
   int ret;

   ret = pipe(comm);
   fail_if(ret != 0);

   fd_handler = ecore_main_fd_handler_add
     (comm[0], 0, _fd_handler_cb, NULL, NULL, NULL);
   fail_if(fd_handler != NULL);

   if (fd_handler)
	   ecore_main_fd_handler_del(fd_handler);

   pipe_close(comm[0]);
   pipe_close(comm[1]);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_main_loop_fd_handler_activate_modify)
{
   Eina_Bool did = EINA_FALSE;
   Ecore_Fd_Handler *fd_handler;
   int comm[2];
   int ret;

   ret = pipe(comm);
   fail_if(ret != 0);

   fd_handler = ecore_main_fd_handler_add
     (comm[0], ECORE_FD_ERROR, _fd_handler_cb, &did, NULL, NULL);
   fail_if(fd_handler == NULL);

   ecore_main_fd_handler_active_set(fd_handler, ECORE_FD_READ);

   ret = pipe_write(comm[1], "e", 1);
   fail_if(ret != 1);

   ecore_main_loop_begin();

   pipe_close(comm[0]);
   pipe_close(comm[1]);

   fail_if(did != EINA_TRUE);

}
EFL_END_TEST

static void
_prepare_null_quit_job_cb(void *data EINA_UNUSED)
{
   ecore_main_loop_quit();
}

// Efl_Loop_Handler sets a NULL prepare callback on every fd handler it
// creates, and deletes the handler without ever setting a real one.
static void
_prepare_null_del_job_cb(void *data)
{
   Efl_Loop_Data *pd = efl_data_scope_get(efl_main_loop_get(),
                                          EFL_LOOP_CLASS);
   Ecore_Fd_Handler *fdh;
   int *fd = data;

   fdh = ecore_main_fd_handler_add(*fd, ECORE_FD_READ, _fd_handler_cb,
                                   NULL, NULL, NULL);
   ck_assert_ptr_nonnull(fdh);
   ecore_main_fd_handler_prepare_callback_set(fdh, NULL, NULL);
   ecore_main_fd_handler_del(fdh);
   ck_assert(!eina_list_data_find(pd->fd_handlers_with_prep, fdh));
   ecore_job_add(_prepare_null_quit_job_cb, NULL);
}

// The handler is freed at the end of the iteration that runs the first job,
// so it must be off the prepare list once deleted. The next iteration
// prepares its fd handlers before it runs the second job: a memory checker
// sees the read of the freed handler if it is still there.
EFL_START_TEST(ecore_test_ecore_main_loop_fd_handler_prepare_null_del)
{
   int comm[2];

   fail_if(pipe(comm) != 0);

   ecore_job_add(_prepare_null_del_job_cb, &comm[0]);
   ecore_main_loop_begin();

   pipe_close(comm[0]);
   pipe_close(comm[1]);
}
EFL_END_TEST

typedef struct
{
   Ecore_Fd_Handler *fdh[3];
   int               prepared[3];
} Prepare_Del_Data;

static void
_prepare_del_next_cb(void *data, Ecore_Fd_Handler *fdh)
{
   Prepare_Del_Data *pdd = data;
   int i;

   for (i = 0; i < 3; i++)
     if (pdd->fdh[i] == fdh) pdd->prepared[i]++;
   if ((fdh == pdd->fdh[0]) && (pdd->fdh[1]))
     {
        ecore_main_fd_handler_del(pdd->fdh[1]);
        pdd->fdh[1] = NULL;
     }
}

static Eina_Bool
_prepare_del_next_read_cb(void *data, Ecore_Fd_Handler *fdh EINA_UNUSED)
{
   Eina_Bool *did = data;

   *did = EINA_TRUE;
   ecore_main_loop_quit();
   return ECORE_CALLBACK_RENEW;
}

// The first prepare callback deletes the handler that comes next in the
// prepare walk. The walk has to skip it and still reach the third one.
// A walk that loses its next node can spin forever instead of failing an
// assertion: the suite timeout catches that.
EFL_START_TEST(ecore_test_ecore_main_loop_fd_handler_prepare_del_next)
{
   Prepare_Del_Data pdd = { { NULL }, { 0 } };
   Eina_Bool did = EINA_FALSE;
   int comm[3][2];
   int i;

   for (i = 0; i < 3; i++)
     {
        fail_if(pipe(comm[i]) != 0);
        pdd.fdh[i] = ecore_main_fd_handler_add
          (comm[i][0], ECORE_FD_READ, _prepare_del_next_read_cb, &did,
           NULL, NULL);
        ck_assert_ptr_nonnull(pdd.fdh[i]);
        ecore_main_fd_handler_prepare_callback_set
          (pdd.fdh[i], _prepare_del_next_cb, &pdd);
     }
   fail_if(pipe_write(comm[2][1], "x", 1) != 1);

   ecore_main_loop_begin();

   ck_assert(did);
   ck_assert_int_ge(pdd.prepared[0], 1);
   ck_assert_int_eq(pdd.prepared[1], 0);
   ck_assert_int_ge(pdd.prepared[2], 1);

   ecore_main_fd_handler_del(pdd.fdh[0]);
   ecore_main_fd_handler_del(pdd.fdh[2]);
   for (i = 0; i < 3; i++)
     {
        pipe_close(comm[i][0]);
        pipe_close(comm[i][1]);
     }
}
EFL_END_TEST

typedef struct
{
   Ecore_Fd_Handler *fdh[4];
   int               prepared[4];
   int               fd;
   int               depth;
   Eina_Bool         nested_done;
} Prepare_Nested_Data;

static Eina_Bool
_prepare_nested_read_cb(void *data EINA_UNUSED,
                        Ecore_Fd_Handler *fdh EINA_UNUSED)
{
   return ECORE_CALLBACK_RENEW;
}

static void
_prepare_nested_cb(void *data, Ecore_Fd_Handler *fdh)
{
   Prepare_Nested_Data *pnd = data;
   int i;

   for (i = 0; i < 4; i++)
     if (pnd->fdh[i] == fdh) pnd->prepared[i]++;

   if ((fdh == pnd->fdh[0]) && (!pnd->depth) && (!pnd->nested_done))
     {
        pnd->depth++;
        ecore_main_fd_handler_del(pnd->fdh[1]);
        pnd->fdh[1] = NULL;
        ecore_main_fd_handler_prepare_callback_set(pnd->fdh[2], NULL, NULL);
        ecore_main_fd_handler_prepare_callback_set
          (pnd->fdh[2], _prepare_nested_cb, pnd);
        pnd->fdh[3] = ecore_main_fd_handler_add
          (pnd->fd, ECORE_FD_READ, _prepare_nested_read_cb, NULL, NULL, NULL);
        ck_assert_ptr_nonnull(pnd->fdh[3]);
        ecore_main_fd_handler_prepare_callback_set
          (pnd->fdh[3], _prepare_nested_cb, pnd);
        ecore_main_loop_iterate();
        pnd->depth--;
        pnd->nested_done = EINA_TRUE;
     }
   else if ((fdh == pnd->fdh[2]) && (!pnd->depth) && (pnd->nested_done))
     ecore_main_loop_quit();
}

// The first prepare callback, in the middle of the walk, deletes the next
// handler, clears and restores the callback of the one after, adds a new
// handler and runs a nested iteration, so a nested walk and its cleanup run
// while the outer walk holds its nodes. The readable pipe keeps the loop
// from sleeping.
EFL_START_TEST(ecore_test_ecore_main_loop_fd_handler_prepare_nested)
{
   Prepare_Nested_Data pnd = { { NULL }, { 0 }, -1, 0, EINA_FALSE };
   int comm[4][2];
   int i;

   for (i = 0; i < 4; i++)
     fail_if(pipe(comm[i]) != 0);
   pnd.fd = comm[3][0];
   for (i = 0; i < 3; i++)
     {
        pnd.fdh[i] = ecore_main_fd_handler_add
          (comm[i][0], ECORE_FD_READ, _prepare_nested_read_cb, NULL,
           NULL, NULL);
        ck_assert_ptr_nonnull(pnd.fdh[i]);
        ecore_main_fd_handler_prepare_callback_set
          (pnd.fdh[i], _prepare_nested_cb, &pnd);
     }
   fail_if(pipe_write(comm[2][1], "x", 1) != 1);

   ecore_main_loop_begin();

   ck_assert(pnd.nested_done);
   ck_assert_int_ge(pnd.prepared[0], 2);
   ck_assert_int_eq(pnd.prepared[1], 0);
   ck_assert_int_ge(pnd.prepared[2], 2);
   ck_assert_int_ge(pnd.prepared[3], 2);

   ecore_main_fd_handler_del(pnd.fdh[0]);
   ecore_main_fd_handler_del(pnd.fdh[2]);
   ecore_main_fd_handler_del(pnd.fdh[3]);
   for (i = 0; i < 4; i++)
     {
        pipe_close(comm[i][0]);
        pipe_close(comm[i][1]);
     }
}
EFL_END_TEST

static Eina_Bool
_event_handler_cb(void *data, int type, void *event)
{
   int *did = data;

   int t1 = type;
   int *e1 = event;

   int t2 = ecore_event_current_type_get();
   int *e2 = ecore_event_current_event_get();

   if (t1 == t2)
      (*did)++;

   if (*e1 == *e2 && (ECORE_EVENT_CUSTOM_1 == *e1 || ECORE_EVENT_CUSTOM_2 == *e1))
      (*did)++;

   return EINA_TRUE;
}

static Eina_Bool
_event_handler_cb2(void *data, int type EINA_UNUSED, void *event EINA_UNUSED)
{
   int *did = data;
   (*did)++;
   return EINA_TRUE;
}

static Eina_Bool
_event_handler_cb3(void *data, int type EINA_UNUSED, void *event EINA_UNUSED)
{
   int *did = data;
   (*did)++;
   return EINA_TRUE;
}

static int *
_event_new(int id)
{
   int *ev = malloc(sizeof(int));

   switch(id)
   {
   case ECORE_EVENT_CUSTOM_1:
      *ev = ECORE_EVENT_CUSTOM_1;
      break;

   case ECORE_EVENT_CUSTOM_2:
      *ev = ECORE_EVENT_CUSTOM_2;
      break;

   default:
      *ev = ECORE_EVENT_NONE;
   }

   return ev;
}

static void
_event_free(void *user_data, void *func_data)
{
   int *did = user_data;
   int *ev = func_data;

   if (ECORE_EVENT_CUSTOM_1 == *ev || ECORE_EVENT_CUSTOM_2 == *ev)
      (*did)++;

   free(ev);
}

static void*
_filter_start(void *data)
{
   int *fdid = data;
   (*fdid)++;
   return NULL;
}

static Eina_Bool
_filter(void *data, void *loop_data EINA_UNUSED, int type EINA_UNUSED, void *event)
{
   Eina_Bool res = EINA_TRUE;
   int *fdid = data;
   int *ev = event;

   if (NULL != event)
   {
      /* Ignore second event */
      if (ECORE_EVENT_CUSTOM_2 == *ev)
      {
         res = EINA_FALSE;
      }
   }

   (*fdid)++;

   return res;
}

static void
_filter_end(void *user_data, void *func_data EINA_UNUSED)
{
   int *fdid = user_data;
   (*fdid)++;
}

static void
_dropped_event_free(void *user_data, void *func_data)
{
   int *freed = user_data;

   (*freed)++;
   free(func_data);
}

/* The loop goes away without iterating again: what a flushed or deleted
 * event leaves on its queue is lost, which valgrind reports. */
EFL_START_TEST(ecore_test_ecore_main_loop_event_flush_before_delivery)
{
   int freed = 0;
   int type;

   type = ecore_event_type_new();
   fail_if(type < 1);

   fail_if(!ecore_event_add(type, malloc(1), _dropped_event_free, &freed));
   ecore_event_type_flush(type);

   ck_assert_int_eq(freed, 1);
}
EFL_END_TEST

/* Same, for an event deleted outside of any walk of the queue. */
EFL_START_TEST(ecore_test_ecore_main_loop_event_del_before_delivery)
{
   Ecore_Event *event;
   int freed = 0;
   int type;

   type = ecore_event_type_new();
   fail_if(type < 1);

   event = ecore_event_add(type, malloc(1), _dropped_event_free, &freed);
   fail_if(!event);
   efl_del((Eo *)event);

   ck_assert_int_eq(freed, 1);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_main_loop_event)
{
   Ecore_Event_Handler *handler, *handler2, *handler3;
   Ecore_Event_Filter *filter_handler;
   Ecore_Event *event;
   Ecore_Event *event2;
   int type, type2;
   int *ev = NULL;
   int did = 0;
   int filter = 0;

   /* Create 2 new event types */
   type = ecore_event_type_new();
   fail_if(type < 1);

   type2 = ecore_event_type_new();
   fail_if(type < 1);

   /* Add handler for new type of event */
   handler = ecore_event_handler_add(type, _event_handler_cb, &did);
   fail_if(handler == NULL);

   /* Add another handler for event which will be deleted in next step */
   handler2 = ecore_event_handler_add(type, _event_handler_cb2, &did);
   fail_if(handler2 == NULL);

   /* Add handler for event which will be filtered */
   handler3 = ecore_event_handler_add(type2, _event_handler_cb3, &did);
   fail_if(handler3 == NULL);

   /* Add filtering mechanism */
   filter_handler = ecore_event_filter_add(_filter_start, _filter, _filter_end, &filter);

   /* Add into main loop three events: one to process, one to filter, one to quit */
   ev = _event_new(ECORE_EVENT_CUSTOM_1);
   event = ecore_event_add(type, ev, _event_free, &did);
   fail_if(event == NULL);

   ev = _event_new(ECORE_EVENT_CUSTOM_2);
   event = ecore_event_add(type2, ev, _event_free, &did);
   fail_if(event == NULL);

   event = ecore_event_add(ECORE_EVENT_SIGNAL_EXIT, NULL, NULL, NULL);
   fail_if(event == NULL);

   /* Add one more events: to check a type */
   event2 = ecore_event_add(ECORE_EVENT_NONE, NULL, NULL, NULL);
   fail_if(event2 != NULL);

   ecore_main_loop_begin();

   /*
      Check internal fail cases:
       event_cbx - 3 increments (4th should be ignored)
       free      - 2 increments
   */
   fail_if(did != 3 + 2); // 5

   /*
      Check filter procedures calls:
       start  - 1 call
       filter - 3 calls
       end    - 1 call
   */
   fail_if(filter != 1 + 3 + 1); // 5

   /* New loop but with new data and without filter and one callback procedure */
   int did2 = 0;
   filter = 0;

   int *old = ecore_event_handler_data_set(handler, &did2);
   int *new = ecore_event_handler_data_get(handler);

   ecore_event_handler_del(handler2);
   ecore_event_filter_del(filter_handler);

   fail_if(*old != did);
   fail_if(*new != did2);

   ev = _event_new(ECORE_EVENT_CUSTOM_1);
   event = ecore_event_add(type, ev, _event_free, &did2);
   fail_if(event == NULL);

   event = ecore_event_add(ECORE_EVENT_SIGNAL_EXIT, NULL, NULL, NULL);
   fail_if(event == NULL);

   ecore_main_loop_begin();

   /*
      Check internal fail cases:
       event_cb - 2 increments in first callback (another one was deleted)
       free     - 1 increment
   */
   fail_if(did2 != 2 + 1); // 3

   /* Filter counter shouldn't change */
   fail_if(filter != 0); // 0
}
EFL_END_TEST

#if 0
static int _log_dom;
#define INF(...) EINA_LOG_DOM_INFO(_log_dom, __VA_ARGS__)

static Eina_Bool
_timer_quit_recursive(void *data EINA_UNUSED)
{
   INF("   _timer_quit_recursive: begin");
   ecore_main_loop_quit(); /* quits inner main loop */
   INF("   _timer_quit_recursive: end");
   return EINA_FALSE;
}

static Eina_Bool
_event_recursive_cb(void *data EINA_UNUSED, int type EINA_UNUSED, void *event EINA_UNUSED)
{
   static int guard = 0;

   /* If we enter this callback more than once, it's wrong! */
   fail_if(guard != 0);
   guard++;

   INF("  event_recursive_cb: begin");

   ecore_timer_add(1.0, _timer_quit_recursive, NULL);
   INF("   add 1.0s timer (once) to trigger _timer_quit_recursive");

   INF("   inner main loop begin (recurse)");
   ecore_main_loop_begin();
   INF("   inner main loop end (recurse)");

   ecore_main_loop_quit(); /* quits outer main loop */

   INF("   guard = %d", guard);
   INF("  event_recursive_cb: end");
   return EINA_FALSE;
}

EFL_START_TEST(ecore_test_ecore_main_loop_event_recursive)
{
   /* This test tests if the event handlers are really called only once when
    * recursive main loops are used and any number of events may have occurred
    * between the beginning and the end of recursive main loop.
    */
   Ecore_Event *e;
   int type;

   _log_dom = eina_log_domain_register("test", EINA_COLOR_CYAN);

   INF("main: begin");

   type = ecore_event_type_new();
   ecore_event_handler_add(type, _event_recursive_cb, NULL);
   e = ecore_event_add(type, NULL, NULL, NULL);
   INF(" add event to trigger cb1: event=%p", e);
   INF(" main loop begin");
   ecore_main_loop_begin();
   INF(" main loop end");

   INF("main: end");
}
EFL_END_TEST
#endif

EFL_START_TEST(ecore_test_ecore_app)
{
   int argc_in = 2;
   const char *argv_in[] = {"arg_str_1", "arg_str2"};

   int argc_out = 0;
   char **argv_out = NULL;

   int pargc;
   char **pargv;

   ecore_app_args_get(&pargc, &pargv);

   ecore_app_args_set(argc_in, argv_in);
   ecore_app_args_get(&argc_out, &argv_out);

   ecore_app_args_set(pargc, (const char**)pargv);

   fail_if(argc_in != argc_out);
   int i;
   for (i = 0; i < argc_out; i++)
     {
        fail_if( 0 != strcmp(argv_in[i], argv_out[i]) );
     }

}
EFL_END_TEST

#ifndef _WIN32
/* Ecore's signal handlers run on the thread's alternate signal stack when it
   has one. A Go program sets one on every thread, and a handler run on a
   goroutine's own stack instead corrupts it: a SIGCHLD from a child it
   spawned was enough. */
EFL_START_TEST(ecore_test_ecore_signal_handlers_onstack)
{
   const int sigs[] = { SIGPIPE, SIGALRM, SIGCHLD, SIGUSR1, SIGUSR2,
                        SIGHUP, SIGQUIT, SIGINT, SIGTERM };
   unsigned int i;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(sigs); i++)
     {
        struct sigaction sa;

        ck_assert_int_eq(sigaction(sigs[i], NULL, &sa), 0);
        ck_assert_msg(sa.sa_flags & SA_SIGINFO,
                      "signal %d does not have ecore's handler", sigs[i]);
        ck_assert_msg(sa.sa_flags & SA_ONSTACK,
                      "signal %d's handler is not SA_ONSTACK", sigs[i]);
     }
}
EFL_END_TEST

/* A signal can land between a system call that failed and the read of its
 * errno, as when a child ends while its parent polls a pipe: the handler of
 * Ecore must leave errno as it found it. */
EFL_START_TEST(ecore_test_ecore_signal_handler_keeps_errno)
{
   int raised, seen;

   errno = EAGAIN;
   raised = raise(SIGUSR1);
   seen = errno;
   ck_assert_int_eq(raised, 0);
   ck_assert_int_eq(seen, EAGAIN);
   ecore_main_loop_iterate();
}
EFL_END_TEST

static void
_thread_noop(void *data EINA_UNUSED, Ecore_Thread *thread EINA_UNUSED)
{
}

static void
_thread_ended(void *data, Ecore_Thread *thread EINA_UNUSED)
{
   Eina_Bool *ended = data;

   *ended = EINA_TRUE;
   ecore_main_loop_quit();
}

/* Runs func on a thread, and tells whether it ended in time. */
static Eina_Bool
_thread_run_wait(Ecore_Thread_Cb func)
{
   Eina_Bool ended = EINA_FALSE;
   Ecore_Timer *timer;
   double end = ecore_time_get() + 5.0;

   if (!ecore_thread_run(func, _thread_ended, _thread_ended, &ended))
     return EINA_FALSE;
   timer = ecore_timer_add(5.0, _quit_cb, NULL);
   /* the child of a fork may still be told the end of a job of its parent,
    * which quits the loop too */
   do
     {
        ecore_main_loop_begin();
     }
   while ((!ended) && (ecore_time_get() < end));
   if (ended) ecore_timer_del(timer);
   return ended;
}

static void
_child_exit(int result_fd, Eina_Bool ok)
{
   char result = ok ? 0 : 1;

   if (write(result_fd, &result, 1) != 1) _exit(1);
   _exit(0);
}

/* Waits up to 3 s for child, and kills it then: whether it exited and told
 * it got through on result_fd. The child does not tell it through its exit
 * code, as under valgrind --leak-check=full that code also counts the
 * memory of the parent's threads, which the child does not have. */
static Eina_Bool
_child_ok(pid_t child, int result_fd)
{
   double end = ecore_time_get() + 3.0;
   char result = 1;
   int status;

   while (waitpid(child, &status, WNOHANG) == 0)
     {
        if (ecore_time_get() > end)
          {
             kill(child, SIGKILL);
             waitpid(child, &status, 0);
             return EINA_FALSE;
          }
        usleep(50);
     }
   if (read(result_fd, &result, 1) != 1) result = 1;
   return WIFEXITED(status) && (result == 0);
}

static int _sync_calls_stop = 0;
static int _sync_calls = 0;
#ifdef __linux__
static int _sync_calls_tid = 0;
#endif

static void *
_sync_count(void *data)
{
   _sync_calls++;
   return data;
}

static void
_sync_call_loop(void *data EINA_UNUSED, Ecore_Thread *thread EINA_UNUSED)
{
#ifdef __linux__
   __atomic_store_n(&_sync_calls_tid, (int)syscall(SYS_gettid), __ATOMIC_RELEASE);
#endif
   while (!__atomic_load_n(&_sync_calls_stop, __ATOMIC_ACQUIRE))
     ecore_main_loop_thread_safe_call_sync(_sync_count, NULL);
}

/* The thread waiting on a call of the main loop is not in a child forked
 * meanwhile: the child neither runs that call nor waits on its lock. The
 * fork is made while the thread sleeps in that wait: it holds no lock of
 * Eina that the child of a plain fork() could not take back. */
EFL_START_TEST(ecore_test_ecore_thread_safe_call_sync_fork_reset)
{
   Eina_Bool ended = EINA_FALSE;
   Eina_Bool child_ok;
   Ecore_Timer *timer;
   int result_pipe[2];
   pid_t child;
   int round, calls;

   __atomic_store_n(&_sync_calls_stop, 0, __ATOMIC_RELEASE);
#ifdef __linux__
   __atomic_store_n(&_sync_calls_tid, 0, __ATOMIC_RELEASE);
#endif
   ck_assert(ecore_thread_run(_sync_call_loop, _thread_ended, _thread_ended, &ended));
   for (round = 0; round < 10; round++)
     {
        ecore_main_loop_iterate_may_block(EINA_TRUE);
        /* the thread asks for its next call, and waits for it */
#ifdef __linux__
        while (!__atomic_load_n(&_sync_calls_tid, __ATOMIC_ACQUIRE))
          {
             usleep(100);
          }
        ck_assert(efl_test_thread_sleep_wait
                    (__atomic_load_n(&_sync_calls_tid, __ATOMIC_ACQUIRE)));
#else
        usleep(1000);
#endif
        ck_assert_int_eq(pipe(result_pipe), 0);
        child = fork();
        ck_assert_int_ge(child, 0);
        if (!child)
          {
             ecore_fork_reset();
             calls = _sync_calls;
             ecore_timer_add(0.2, _quit_cb, NULL);
             ecore_main_loop_begin();
             _child_exit(result_pipe[1], _sync_calls == calls);
          }
        close(result_pipe[1]);
        child_ok = _child_ok(child, result_pipe[0]);
        close(result_pipe[0]);
        if (!child_ok) break;
     }
   __atomic_store_n(&_sync_calls_stop, 1, __ATOMIC_RELEASE);
   timer = ecore_timer_add(5.0, _quit_cb, NULL);
   ecore_main_loop_begin();
   ck_assert(ended);
   ecore_timer_del(timer);
   ck_assert_msg(round == 10, "child %d failed", round);
}
EFL_END_TEST

static int _retry_flush_stop = 0;
static int _retry_flush_posted = 0;
static int _retry_flush_cancels = 0;
static struct rlimit _retry_flush_rlimit;
static Eina_Bool _retry_flush_feedback;
static Eina_Bool _retry_flush_returned;
static Eina_Bool _retry_flush_ended_early;
static Eina_Bool _retry_flush_second_ended;
static int _retry_flush_ends;
static Ecore_Thread *_retry_flush_ended_job;

typedef enum
{
   RETRY_FLUSH_READY,
   RETRY_FLUSH_SKIP,
   RETRY_FLUSH_ERROR
} Retry_Flush_State;

static void _retry_flush_call(void *data);

static void *
_retry_flush_poster(void *data EINA_UNUSED)
{
   int i;

   for (i = 0; (i < 50000) && !__atomic_load_n(&_retry_flush_stop, __ATOMIC_ACQUIRE); i++)
     {
        usleep(100);
     }
   ecore_main_loop_thread_safe_call_async(_retry_flush_call, NULL);
   __atomic_store_n(&_retry_flush_posted, 1, __ATOMIC_RELEASE);
   return NULL;
}

static void *
_retry_flush_noop_thread(void *data EINA_UNUSED)
{
   return NULL;
}

/* Starts a thread that posts _retry_flush_call() to the main loop once released, then
 * forbids new threads. Root and CAP_SYS_RESOURCE are not bound by the limit:
 * then no thread creation fails, and the test is skipped. */
static Retry_Flush_State
_retry_flush_limit(pthread_t *poster)
{
   Retry_Flush_State state = RETRY_FLUSH_ERROR;
   struct rlimit none;
   pthread_t probe;

   _retry_flush_stop = 0;
   _retry_flush_posted = 0;
   _retry_flush_cancels = 0;
   if (pthread_create(poster, NULL, _retry_flush_poster, NULL) != 0)
     return RETRY_FLUSH_ERROR;
   if (getrlimit(RLIMIT_NPROC, &_retry_flush_rlimit) == 0)
     {
        none = _retry_flush_rlimit;
        none.rlim_cur = 1;
        if (setrlimit(RLIMIT_NPROC, &none) == 0)
          {
             if (pthread_create(&probe, NULL, _retry_flush_noop_thread, NULL) == 0)
               {
                  pthread_join(probe, NULL);
                  setrlimit(RLIMIT_NPROC, &_retry_flush_rlimit);
                  state = RETRY_FLUSH_SKIP;
               }
             else state = RETRY_FLUSH_READY;
          }
     }
   if (state != RETRY_FLUSH_READY)
     {
        __atomic_store_n(&_retry_flush_stop, 1, __ATOMIC_RELEASE);
        pthread_join(*poster, NULL);
     }
   return state;
}

/* Releases the poster, and waits (3 s at most) for its call to be posted. */
static Eina_Bool
_retry_flush_post(void)
{
   int i;

   __atomic_store_n(&_retry_flush_stop, 1, __ATOMIC_RELEASE);
   for (i = 0; (i < 30000) && !__atomic_load_n(&_retry_flush_posted, __ATOMIC_ACQUIRE); i++)
     {
        usleep(100);
     }
   return __atomic_load_n(&_retry_flush_posted, __ATOMIC_ACQUIRE);
}

static void
_retry_flush_cancel(void *data EINA_UNUSED, Ecore_Thread *thread EINA_UNUSED)
{
   _retry_flush_cancels++;
}

static void
_retry_flush_job_end(void *data EINA_UNUSED, Ecore_Thread *thread)
{
   if (!_retry_flush_returned) _retry_flush_ended_early = EINA_TRUE;
   _retry_flush_ended_job = thread;
   _retry_flush_ends++;
}

static void
_retry_flush_second_end(void *data EINA_UNUSED, Ecore_Thread *thread EINA_UNUSED)
{
   _retry_flush_second_ended = EINA_TRUE;
}

static Ecore_Thread *
_retry_flush_job_run(Ecore_Thread_Cb func_end)
{
   if (_retry_flush_feedback)
     return ecore_thread_feedback_run(_thread_noop, NULL, func_end,
                                      _retry_flush_cancel, NULL, EINA_FALSE);
   return ecore_thread_run(_thread_noop, func_end, _retry_flush_cancel, NULL);
}

/* Lets threads be made again and starts a second job, whose worker would take
 * the first one before it if it could, then runs the loop until the second
 * job has ended. */
static void
_retry_flush_call(void *data EINA_UNUSED)
{
   double end = ecore_time_get() + 3.0;

   setrlimit(RLIMIT_NPROC, &_retry_flush_rlimit);
   if (!_retry_flush_job_run(_retry_flush_second_end)) return;
   while (!_retry_flush_second_ended && (ecore_time_get() < end))
     {
        ecore_main_loop_iterate();
        usleep(100);
     }
}

/* When no thread can be created, the calls waiting for the main loop run,
 * and a callback may start a job and run the loop. The job that waits for its
 * thread must not be run, ended and freed before its handle is returned. */
EFL_START_TEST(ecore_test_ecore_thread_run_retry_flush)
{
   pthread_t thread;
   int feedback;

   for (feedback = 0; feedback < 2; feedback++)
     {
        Retry_Flush_State state;
        Ecore_Thread *job = NULL;
        Eina_Bool posted;
        double end;

        _retry_flush_feedback = feedback;
        _retry_flush_returned = EINA_FALSE;
        _retry_flush_ended_early = EINA_FALSE;
        _retry_flush_second_ended = EINA_FALSE;
        _retry_flush_ends = 0;
        state = _retry_flush_limit(&thread);
        if (state == RETRY_FLUSH_SKIP)
          {
             fprintf(stderr, "thread_run_retry_flush: skipped, RLIMIT_NPROC is not enforced\n");
             return;
          }
        ck_assert_int_eq(state, RETRY_FLUSH_READY);
        posted = _retry_flush_post();
        if (posted) job = _retry_flush_job_run(_retry_flush_job_end);
        _retry_flush_returned = EINA_TRUE;
        setrlimit(RLIMIT_NPROC, &_retry_flush_rlimit);
        pthread_join(thread, NULL);
        ck_assert(posted);
        ck_assert_msg(_retry_flush_second_ended, "the flush did not run");
        ck_assert_msg(!_retry_flush_ended_early,
                      "the job ended before its handle was returned");
        ck_assert_ptr_nonnull(job);
        end = ecore_time_get() + 3.0;
        while ((!_retry_flush_ends || ecore_thread_active_get()) &&
               (ecore_time_get() < end))
          {
             ecore_main_loop_iterate();
             usleep(100);
          }
        ck_assert_int_eq(_retry_flush_ends, 1);
        ck_assert_ptr_eq(_retry_flush_ended_job, job);
        ck_assert_int_eq(_retry_flush_cancels, 0);
     }
}
EFL_END_TEST

#ifdef __GLIBC__
/* Runs scenario in a child that has no Ecore_Thread worker yet, and tells
 * whether it returned EINA_TRUE within timeout seconds. */
static Eina_Bool
_scenario_in_child(Eina_Bool (*scenario)(void), double timeout)
{
   int result_pipe[2];
   pid_t child;
   double end;
   char result = 1;
   int status;

   ck_assert_int_eq(pipe(result_pipe), 0);
   child = fork();
   ck_assert_int_ge(child, 0);
   if (!child)
     {
        ecore_fork_reset();
        _child_exit(result_pipe[1], scenario());
     }
   close(result_pipe[1]);
   end = ecore_time_get() + timeout;
   while (waitpid(child, &status, WNOHANG) == 0)
     {
        if (ecore_time_get() > end)
          {
             kill(child, SIGKILL);
             waitpid(child, &status, 0);
             close(result_pipe[0]);
             return EINA_FALSE;
          }
        usleep(1000);
     }
   if (read(result_pipe[0], &result, 1) != 1) result = 1;
   close(result_pipe[0]);
   return WIFEXITED(status) && (result == 0);
}

static int _jobs_ended = 0;
static int _jobs_cancelled = 0;

static void
_thread_count_end(void *data EINA_UNUSED, Ecore_Thread *thread EINA_UNUSED)
{
   _jobs_ended++;
}

static void
_thread_count_cancel(void *data EINA_UNUSED, Ecore_Thread *thread EINA_UNUSED)
{
   _jobs_cancelled++;
}

/* The child of _scenario_in_child() inherits the timer of the suite, that
 * ends it after 5 s: the wait gives up before. */
static Eina_Bool
_jobs_ended_wait(int wanted)
{
   double end = ecore_time_get() + 4.0;

   while ((_jobs_ended < wanted) && (ecore_time_get() < end))
     {
        ecore_main_loop_iterate();
        usleep(1000);
     }
   return _jobs_ended >= wanted;
}

static unsigned int _worker_stall_us = 0;
static int _worker_stall_armed = 0;
static int _worker_stalled = 0;
static int _worker_stall_exited = 0;
static pthread_key_t _worker_stall_key;
static Eina_Bool _worker_stall_key_ready = EINA_FALSE;
static int (*_spin_unlock_real)(pthread_spinlock_t *lock);
static int _worker_hold_armed = 0;
static int _worker_held = 0;
static int _worker_hold_end = 0;

/* The worker of Ecore_Thread that finds no job left releases the lock of
 * its queues twice from the moment it is named: after it looked for a job,
 * and after it decided that it leaves. The second release is followed by a
 * pause, which widens the window of its exit without any message of the
 * logs, that a release build does not have. */
static void
_worker_stall_exit(void *data EINA_UNUSED)
{
   __atomic_store_n(&_worker_stall_exited, 1, __ATOMIC_RELEASE);
}

static void
_worker_stall_check(void)
{
   static __thread int releases = 0;
   char name[32];

   if (pthread_getname_np(pthread_self(), name, sizeof(name))) return;
   if (strcmp(name, "Ethread-worker")) return;
   if (++releases != 2) return;
   __atomic_store_n(&_worker_stalled, 1, __ATOMIC_RELEASE);
   if (_worker_stall_key_ready)
     pthread_setspecific(_worker_stall_key, &_worker_stall_exited);
   usleep(_worker_stall_us);
}

/* The same release as above, but the worker stays there with the lock held,
 * until the test tells it to go. */
static void
_worker_hold_check(void)
{
   static __thread int releases = 0;
   char name[32];

   if (pthread_getname_np(pthread_self(), name, sizeof(name))) return;
   if (strcmp(name, "Ethread-worker")) return;
   if (++releases != 2) return;
   __atomic_store_n(&_worker_held, 1, __ATOMIC_RELEASE);
   while (!__atomic_load_n(&_worker_hold_end, __ATOMIC_ACQUIRE))
     {
        usleep(1000);
     }
}

/* Defined for the libraries to find it first: they take it from the test. */
__attribute__((visibility("default"))) int
pthread_spin_unlock(pthread_spinlock_t *lock)
{
   int ret;

   if (!_spin_unlock_real)
     _spin_unlock_real = dlsym(RTLD_NEXT, "pthread_spin_unlock");
   if (__atomic_load_n(&_worker_hold_armed, __ATOMIC_ACQUIRE))
     _worker_hold_check();
   ret = _spin_unlock_real(lock);
   if (__atomic_load_n(&_worker_stall_armed, __ATOMIC_ACQUIRE))
     _worker_stall_check();
   return ret;
}

static void
_worker_stall_set(unsigned int stall_us)
{
   _worker_stall_us = stall_us;
   __atomic_store_n(&_worker_stalled, 0, __ATOMIC_RELEASE);
   __atomic_store_n(&_worker_stall_armed, 1, __ATOMIC_RELEASE);
}

static Eina_Bool
_worker_stalled_wait(void)
{
   double end = ecore_time_get() + 4.0;

   while (!__atomic_load_n(&_worker_stalled, __ATOMIC_ACQUIRE) &&
          (ecore_time_get() < end))
     {
        ecore_main_loop_iterate();
        usleep(1000);
     }
   return __atomic_load_n(&_worker_stalled, __ATOMIC_ACQUIRE);
}

/* A child forked while a worker of its parent holds a lock of Ecore_Thread
 * runs threads of its own. The fork is made while the worker, that found no
 * job left, counts itself out: it holds the lock of the pending jobs, and
 * no lock of Eina that the child of a plain fork() could not take back. */
EFL_START_TEST(ecore_test_ecore_thread_fork_reset)
{
   Eina_Bool ended = EINA_FALSE;
   Ecore_Timer *timer;
   int result_pipe[2];
   pid_t child;
   double end;

   __atomic_store_n(&_worker_hold_armed, 1, __ATOMIC_RELEASE);
   ck_assert(ecore_thread_run(_thread_noop, _thread_ended, _thread_ended, &ended));
   /* the main loop stays out: it would wait on the lock the worker holds */
   end = ecore_time_get() + 4.0;
   while (!__atomic_load_n(&_worker_held, __ATOMIC_ACQUIRE) &&
          (ecore_time_get() < end))
     {
        usleep(1000);
     }
   ck_assert(__atomic_load_n(&_worker_held, __ATOMIC_ACQUIRE));

   ck_assert_int_eq(pipe(result_pipe), 0);
   child = fork();
   ck_assert_int_ge(child, 0);
   if (!child)
     {
        __atomic_store_n(&_worker_hold_armed, 0, __ATOMIC_RELEASE);
        ecore_fork_reset();
        _child_exit(result_pipe[1], _thread_run_wait(_thread_noop));
     }
   __atomic_store_n(&_worker_hold_armed, 0, __ATOMIC_RELEASE);
   __atomic_store_n(&_worker_hold_end, 1, __ATOMIC_RELEASE);
   close(result_pipe[1]);
   ck_assert_msg(_child_ok(child, result_pipe[0]), "child failed");
   close(result_pipe[0]);

   timer = ecore_timer_add(5.0, _quit_cb, NULL);
   if (!ended) ecore_main_loop_begin();
   ck_assert(ended);
   ecore_timer_del(timer);
}
EFL_END_TEST

/* A worker that found no job left and goes away does not leave the next
 * job without a worker: the job was queued while the worker counted as
 * running, and the limit of workers was reached. */
static Eina_Bool
_scenario_leaving_worker_keeps_job(void)
{
   _jobs_ended = 0;
   _worker_stall_set(300000);
   ecore_thread_max_set(1);
   if (!ecore_thread_run(_thread_noop, _thread_count_end,
                         _thread_count_end, NULL))
     return EINA_FALSE;
   if (!_worker_stalled_wait()) return EINA_FALSE;
   if (!ecore_thread_run(_thread_noop, _thread_count_end,
                         _thread_count_end, NULL))
     return EINA_FALSE;
   return _jobs_ended_wait(2);
}

EFL_START_TEST(ecore_test_ecore_thread_leaving_worker_keeps_job)
{
   ck_assert(_scenario_in_child(_scenario_leaving_worker_keeps_job, 20.0));
}
EFL_END_TEST

/* ecore_shutdown() frees the locks and the calls of the main loop that a
 * worker still leaving uses: it returns once the thread has ended. */
static Eina_Bool
_scenario_shutdown_waits_for_workers(void)
{
   int left;

   if (pthread_key_create(&_worker_stall_key, _worker_stall_exit))
     return EINA_FALSE;
   _worker_stall_key_ready = EINA_TRUE;
   _worker_stall_set(300000);
   if (!ecore_thread_run(_thread_noop, NULL, NULL, NULL))
     return EINA_FALSE;
   if (!_worker_stalled_wait()) return EINA_FALSE;
   do
     {
        left = ecore_shutdown();
     } while (left > 0);
   return __atomic_load_n(&_worker_stall_exited, __ATOMIC_ACQUIRE);
}

EFL_START_TEST(ecore_test_ecore_thread_shutdown_waits_for_workers)
{
   ck_assert(_scenario_in_child(_scenario_shutdown_waits_for_workers, 20.0));
}
EFL_END_TEST

static int _stuck_started = 0;
static int _stuck_exited = 0;
static int _stuck_ends = 0;
static int _stuck_errors = 0;
static int _stuck_fd[2];
static int _stuck_notifies = 0;
static int _stuck_feedback = -1;
static Eina_Bool _stuck_direct = EINA_FALSE;
static Eina_Bool _stuck_wake_before_init = EINA_FALSE;
static pthread_key_t _stuck_key;

static void
_stuck_exit(void *data EINA_UNUSED)
{
   __atomic_store_n(&_stuck_exited, 1, __ATOMIC_RELEASE);
}

/* A job in a call that nothing wakes up, that does not look at its
 * cancellation. */
static void
_stuck_job(void *data EINA_UNUSED, Ecore_Thread *thread)
{
   char c;

   pthread_setspecific(_stuck_key, &_stuck_exited);
   __atomic_store_n(&_stuck_started, 1, __ATOMIC_RELEASE);
   if (read(_stuck_fd[0], &c, 1) != 1) return;
   __atomic_store_n(&_stuck_feedback, !!ecore_thread_feedback(thread, NULL),
                    __ATOMIC_RELEASE);
}

static void
_stuck_notify(void *data EINA_UNUSED, Ecore_Thread *thread EINA_UNUSED,
              void *msg_data EINA_UNUSED)
{
   _stuck_notifies++;
}

static void
_stuck_end(void *data EINA_UNUSED, Ecore_Thread *thread EINA_UNUSED)
{
   _stuck_ends++;
}

static void
_log_count_errors(const Eina_Log_Domain *domain EINA_UNUSED,
                  Eina_Log_Level level, const char *file EINA_UNUSED,
                  const char *fnc EINA_UNUSED, int line EINA_UNUSED,
                  const char *fmt EINA_UNUSED, void *data EINA_UNUSED,
                  va_list args EINA_UNUSED)
{
   if (level == EINA_LOG_LEVEL_ERR) _stuck_errors++;
}

/* The old job wakes up, reports with ecore_thread_feedback() and returns:
 * the thread ends, nothing it posts is run, and nothing is touched that the
 * shutdown freed. */
static Eina_Bool
_stuck_job_wake(void)
{
   char c = 'x';
   double end;
   int i;

   if (write(_stuck_fd[1], &c, 1) != 1) return EINA_FALSE;
   for (i = 0; (i < 4000) && !__atomic_load_n(&_stuck_exited, __ATOMIC_ACQUIRE); i++)
     {
        usleep(1000);
     }
   if (!__atomic_load_n(&_stuck_exited, __ATOMIC_ACQUIRE)) return EINA_FALSE;
   end = ecore_time_get() + 0.2;
   while (ecore_time_get() < end)
     {
        ecore_main_loop_iterate();
        usleep(1000);
     }
   if (__atomic_load_n(&_stuck_feedback, __ATOMIC_ACQUIRE) != 0) return EINA_FALSE;
   return (_stuck_ends == 0) && (_stuck_notifies == 0);
}

/* ecore_shutdown() does not wait for ever for a job that never returns: it
 * logs an error and goes on. A later ecore_init() has its own Ecore_Thread,
 * that the thread of the old job does not touch when the job returns,
 * whether it returns before or after that ecore_init(). */
static Eina_Bool
_scenario_shutdown_leaves_stuck_job(void)
{
   double start, end;
   int i;

   if (pthread_key_create(&_stuck_key, _stuck_exit)) return EINA_FALSE;
   if (pipe(_stuck_fd)) return EINA_FALSE;
   eina_log_print_cb_set(_log_count_errors, NULL);
   /* a feedback job either way: only those reach the check of the feedback */
   if (!ecore_thread_feedback_run(_stuck_job, _stuck_notify, _stuck_end,
                                  _stuck_end, NULL, _stuck_direct))
     return EINA_FALSE;
   for (i = 0; (i < 4000) && !__atomic_load_n(&_stuck_started, __ATOMIC_ACQUIRE); i++)
     {
        usleep(1000);
     }
   if (!__atomic_load_n(&_stuck_started, __ATOMIC_ACQUIRE)) return EINA_FALSE;

   start = ecore_time_get();
   if (ecore_shutdown() != 0) return EINA_FALSE;
   end = ecore_time_get();
   if ((end - start) > 3.0) return EINA_FALSE;
   if (_stuck_errors != 1) return EINA_FALSE;

   if (_stuck_wake_before_init && !_stuck_job_wake()) return EINA_FALSE;

   /* a new Ecore_Thread runs jobs while the old thread is stuck */
   if (ecore_init() < 1) return EINA_FALSE;
   _jobs_ended = 0;
   for (i = 0; i < 20; i++)
     {
        if (!ecore_thread_run(_thread_noop, _thread_count_end,
                              _thread_count_end, NULL))
          return EINA_FALSE;
     }
   if (!_jobs_ended_wait(20)) return EINA_FALSE;

   if (!_stuck_wake_before_init && !_stuck_job_wake()) return EINA_FALSE;
   if (_jobs_ended != 20) return EINA_FALSE;
   if (ecore_shutdown() != 0) return EINA_FALSE;
   return _stuck_errors == 1;
}

EFL_START_TEST(ecore_test_ecore_thread_shutdown_leaves_stuck_job)
{
   _stuck_direct = EINA_FALSE;
   _stuck_wake_before_init = EINA_FALSE;
   ck_assert(_scenario_in_child(_scenario_shutdown_leaves_stuck_job, 20.0));
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_thread_shutdown_leaves_stuck_job_wakes_early)
{
   _stuck_direct = EINA_FALSE;
   _stuck_wake_before_init = EINA_TRUE;
   ck_assert(_scenario_in_child(_scenario_shutdown_leaves_stuck_job, 20.0));
}
EFL_END_TEST

/* The same with a job that has a thread of its own, as the vsync of ecore_x
 * does. */
EFL_START_TEST(ecore_test_ecore_thread_shutdown_leaves_stuck_direct_job)
{
   _stuck_direct = EINA_TRUE;
   _stuck_wake_before_init = EINA_FALSE;
   ck_assert(_scenario_in_child(_scenario_shutdown_leaves_stuck_job, 20.0));
}
EFL_END_TEST

/* The job reports with ecore_thread_feedback() after ecore_shutdown() has
 * returned and Ecore is shut down for good. */
EFL_START_TEST(ecore_test_ecore_thread_shutdown_leaves_stuck_direct_job_wakes_early)
{
   _stuck_direct = EINA_TRUE;
   _stuck_wake_before_init = EINA_TRUE;
   ck_assert(_scenario_in_child(_scenario_shutdown_leaves_stuck_job, 20.0));
}
EFL_END_TEST

#ifdef __GLIBC__
static __thread Eina_Bool _post_stall_armed = EINA_FALSE;
static int _post_stalled = 0;
static int _post_stall_end = 0;
static int (*_mutex_unlock_real)(pthread_mutex_t *mutex);

/* Defined for the libraries to find it first. The thread that armed the
 * stall pauses at the next lock it releases. */
__attribute__((visibility("default"))) int
pthread_mutex_unlock(pthread_mutex_t *mutex)
{
   int ret;

   if (!_mutex_unlock_real)
     _mutex_unlock_real = dlsym(RTLD_NEXT, "pthread_mutex_unlock");
   ret = _mutex_unlock_real(mutex);
   if (_post_stall_armed)
     {
        _post_stall_armed = EINA_FALSE;
        __atomic_store_n(&_post_stalled, 1, __ATOMIC_RELEASE);
        while (!__atomic_load_n(&_post_stall_end, __ATOMIC_ACQUIRE))
          {
             usleep(1000);
          }
     }
   return ret;
}

static void
_post_stalled_job(void *data EINA_UNUSED, Ecore_Thread *thread)
{
   _post_stall_armed = EINA_TRUE;
   ecore_thread_feedback(thread, NULL);
}

/* A child forked while a thread of the parent posts its feedback does not
 * wait for that post when it leaves a job behind in ecore_shutdown(). */
static Eina_Bool
_scenario_fork_in_feedback_post(void)
{
   pid_t pid;
   int status = -1;
   int i;

   if (pthread_key_create(&_stuck_key, _stuck_exit)) return EINA_FALSE;
   if (pipe(_stuck_fd)) return EINA_FALSE;
   if (!ecore_thread_feedback_run(_post_stalled_job, _stuck_notify, NULL,
                                  NULL, NULL, EINA_TRUE))
     return EINA_FALSE;
   for (i = 0; (i < 4000) && !__atomic_load_n(&_post_stalled, __ATOMIC_ACQUIRE); i++)
     {
        usleep(1000);
     }
   if (!__atomic_load_n(&_post_stalled, __ATOMIC_ACQUIRE)) return EINA_FALSE;

   pid = fork();
   if (pid < 0) return EINA_FALSE;
   if (!pid)
     {
        ecore_fork_reset();
        if (!ecore_thread_run(_stuck_job, NULL, NULL, NULL)) _exit(1);
        for (i = 0;
             (i < 4000) && !__atomic_load_n(&_stuck_started, __ATOMIC_ACQUIRE);
             i++)
          {
             usleep(1000);
          }
        if (!__atomic_load_n(&_stuck_started, __ATOMIC_ACQUIRE)) _exit(1);
        _exit(ecore_shutdown() != 0);
     }
   /* the child spins for ever in ecore_shutdown() when it waits for the
    * post: it is killed, not left behind */
   for (i = 0; i < 5000; i++)
     {
        if (waitpid(pid, &status, WNOHANG) != 0) break;
        usleep(1000);
     }
   if (i == 5000)
     {
        kill(pid, SIGKILL);
        waitpid(pid, &status, 0);
        status = -1;
     }
   __atomic_store_n(&_post_stall_end, 1, __ATOMIC_RELEASE);
   return WIFEXITED(status) && (WEXITSTATUS(status) == 0);
}

EFL_START_TEST(ecore_test_ecore_thread_fork_in_feedback_post)
{
   ck_assert(_scenario_in_child(_scenario_fork_in_feedback_post, 10.0));
}
EFL_END_TEST
#endif

static void *
_nproc_probe_run(void *data EINA_UNUSED)
{
   return NULL;
}

/* RLIMIT_NPROC does not hold back root, or a user with CAP_SYS_RESOURCE:
 * only trying to start a thread says if the limit binds this process. */
static Eina_Bool
_nproc_limit_set(struct rlimit *saved)
{
   struct rlimit low;
   pthread_t probe;

   if (getrlimit(RLIMIT_NPROC, saved)) return EINA_FALSE;
   low = *saved;
   low.rlim_cur = 1;
   if (setrlimit(RLIMIT_NPROC, &low)) return EINA_FALSE;
   if (pthread_create(&probe, NULL, _nproc_probe_run, NULL))
     return EINA_TRUE;
   pthread_join(probe, NULL);
   setrlimit(RLIMIT_NPROC, saved);
   return EINA_FALSE;
}

static void (*_threads_init_hook)(void) = NULL;
static void (*_threads_shutdown_hook)(void) = NULL;

/* The libraries find this eina_threads_init() first. ecore_thread_run()
 * and ecore_thread_feedback_run() call it once the job is queued and the
 * lock of the queue let go, before they start a worker for the job: an
 * armed hook runs there. */
int
eina_threads_init(void)
{
   static int (*real)(void) = NULL;
   void (*hook)(void);

   if (!real) real = (int (*)(void))dlsym(RTLD_NEXT, "eina_threads_init");
   hook = __atomic_exchange_n(&_threads_init_hook, NULL, __ATOMIC_ACQ_REL);
   if (hook) hook();
   return real();
}

/* Found first too. ecore_thread_feedback_run() calls it when its last try
 * to start a worker failed, with the lock of the queue let go again,
 * before it decides to cancel the job. */
int
eina_threads_shutdown(void)
{
   static int (*real)(void) = NULL;
   void (*hook)(void);

   if (!real) real = (int (*)(void))dlsym(RTLD_NEXT, "eina_threads_shutdown");
   hook = __atomic_exchange_n(&_threads_shutdown_hook, NULL, __ATOMIC_ACQ_REL);
   if (hook) hook();
   return real();
}

static int _job_taken_go = 0;
static int _job_taken_hooks_ran = 0;
static Eina_Bool _job_taken_limited = EINA_FALSE;
static struct rlimit _job_taken_saved;

static void
_thread_wait_go(void *data EINA_UNUSED, Ecore_Thread *thread EINA_UNUSED)
{
   while (!__atomic_load_n(&_job_taken_go, __ATOMIC_ACQUIRE))
     {
        usleep(1000);
     }
}

/* The worker of the first job takes the queued one, ends it and leaves. */
static void
_job_taken_release(void)
{
   double end = ecore_time_get() + 2.0;

   _job_taken_hooks_ran++;
   __atomic_store_n(&_job_taken_go, 1, __ATOMIC_RELEASE);
   while ((ecore_thread_active_get() > 0) && (ecore_time_get() < end))
     {
        usleep(1000);
     }
}

/* No thread can start from now on. */
static void
_job_taken_limit(void)
{
   _job_taken_hooks_ran++;
   _job_taken_limited = _nproc_limit_set(&_job_taken_saved);
}

static void
_job_taken_release_limit(void)
{
   _job_taken_release();
   _job_taken_limit();
}

/* The worker that was there when the job was queued took it, then left,
 * while the thread for the job failed to start: the job ran and ends, it
 * is not cancelled and freed under the worker that ran it. The worker
 * takes the job before the first try to start a thread, or, with
 * after_retry, once the last try failed. */
static Eina_Bool
_job_taken_check(Eina_Bool feedback, Eina_Bool after_retry)
{
   Ecore_Thread *taken;

   if (!ecore_thread_run(_thread_wait_go, _thread_count_end,
                         _thread_count_cancel, NULL))
     return EINA_FALSE;
   if (after_retry)
     {
        _threads_init_hook = _job_taken_limit;
        _threads_shutdown_hook = _job_taken_release;
     }
   else
     _threads_init_hook = _job_taken_release_limit;
   if (feedback)
     taken = ecore_thread_feedback_run(_thread_noop, NULL, _thread_count_end,
                                       _thread_count_cancel, NULL, EINA_FALSE);
   else
     taken = ecore_thread_run(_thread_noop, _thread_count_end,
                              _thread_count_cancel, NULL);
   _threads_init_hook = NULL;
   _threads_shutdown_hook = NULL;
   __atomic_store_n(&_job_taken_go, 1, __ATOMIC_RELEASE);
   if (!_job_taken_hooks_ran)
     {
        fprintf(stderr, "ecore_test_ecore_thread_failed_start_job_taken: "
                "eina_threads_init() is no longer called where the job "
                "waits for a thread\n");
        return EINA_FALSE;
     }
   if (!_job_taken_limited)
     {
        fprintf(stderr, "ecore_test_ecore_thread_failed_start_job_taken: "
                "skipped, RLIMIT_NPROC does not stop this user from starting "
                "a thread: run it as non-root\n");
        return EINA_TRUE;
     }
   setrlimit(RLIMIT_NPROC, &_job_taken_saved);
   if (after_retry && (_job_taken_hooks_ran != 2))
     {
        fprintf(stderr, "ecore_test_ecore_thread_failed_start_job_taken: "
                "eina_threads_shutdown() is no longer called after the "
                "last failed start\n");
        return EINA_FALSE;
     }
   return taken && _jobs_ended_wait(2) && (_jobs_cancelled == 0);
}

static Eina_Bool
_scenario_failed_start_job_taken(void)
{
   return _job_taken_check(EINA_FALSE, EINA_FALSE);
}

static Eina_Bool
_scenario_failed_start_feedback_job_taken(void)
{
   return _job_taken_check(EINA_TRUE, EINA_FALSE);
}

static Eina_Bool
_scenario_failed_start_feedback_job_taken_after_retry(void)
{
   return _job_taken_check(EINA_TRUE, EINA_TRUE);
}

EFL_START_TEST(ecore_test_ecore_thread_failed_start_job_taken)
{
   ck_assert(_scenario_in_child(_scenario_failed_start_job_taken, 20.0));
   ck_assert(_scenario_in_child(_scenario_failed_start_feedback_job_taken, 20.0));
   ck_assert(_scenario_in_child(_scenario_failed_start_feedback_job_taken_after_retry,
                                20.0));
}
EFL_END_TEST

/* A worker given back after its job failed to start goes to the recycle list
 * of Ecore_Thread, not to the allocator. The test allocates the memory of
 * that worker itself: the allocator would hand it the same block, the
 * recycle list gives it to the next job instead. */
static Eina_Bool
_scenario_failed_start_recycles_worker(void)
{
   Ecore_Thread *first, *next;
   struct rlimit saved;
   Eina_Bool ok;
   void *taken;
   size_t size;

   _jobs_ended = 0;
   _jobs_cancelled = 0;
   first = ecore_thread_run(_thread_noop, _thread_count_end,
                            _thread_count_end, NULL);
   if (!first || !_jobs_ended_wait(1)) return EINA_FALSE;
   /* the worker of the job is gone: starting one is what fails below */
   while (ecore_thread_active_get() > 0)
     {
        ecore_main_loop_iterate();
        usleep(1000);
     }

   size = malloc_usable_size(first);
   if (!_nproc_limit_set(&saved))
     {
        fprintf(stderr, "ecore_test_ecore_thread_failed_start_recycles_worker: "
                "skipped, RLIMIT_NPROC does not stop this user from starting "
                "a thread: run it as non-root\n");
        return EINA_TRUE;
     }
   ok = !ecore_thread_feedback_run(_thread_noop, NULL, _thread_count_end,
                                   _thread_count_cancel, NULL, EINA_FALSE);
   setrlimit(RLIMIT_NPROC, &saved);
   ok = ok && (_jobs_cancelled == 1);

   taken = calloc(1, size);
   ok = ok && (taken != (void *)first);
   free(taken);

   next = ecore_thread_run(_thread_noop, _thread_count_end,
                           _thread_count_end, NULL);
   ok = ok && (next == first);
   return ok && _jobs_ended_wait(2);
}

EFL_START_TEST(ecore_test_ecore_thread_failed_start_recycles_worker)
{
   ck_assert(_scenario_in_child(_scenario_failed_start_recycles_worker, 20.0));
}
EFL_END_TEST

#ifdef __linux__
static int
_process_threads_count(void)
{
   DIR *dir = opendir("/proc/self/task");
   struct dirent *entry;
   int count = 0;

   if (!dir) return -1;
   while ((entry = readdir(dir)))
     {
        if (entry->d_name[0] != '.') count++;
     }
   closedir(dir);
   return count;
}

/* The worker of the first job is gone, but the main loop has run neither the
 * end of that job nor the join of the worker: a start that fails runs both,
 * and the join takes the lock of the queues. */
static Eina_Bool
_unjoined_worker_check(Eina_Bool feedback)
{
   Ecore_Thread *failed;
   struct rlimit saved;
   int threads, i;

   _jobs_ended = 0;
   _jobs_cancelled = 0;
   threads = _process_threads_count();
   if (!ecore_thread_run(_thread_noop, _thread_count_end,
                         _thread_count_cancel, NULL))
     return EINA_FALSE;
   for (i = 0; (i < 4000) && (_process_threads_count() != threads); i++)
     {
        usleep(1000);
     }
   if ((_process_threads_count() != threads) || _jobs_ended) return EINA_FALSE;

   if (!_nproc_limit_set(&saved))
     {
        fprintf(stderr, "ecore_test_ecore_thread_failed_start_unjoined_worker: "
                "skipped, RLIMIT_NPROC does not stop this user from starting "
                "a thread: run it as non-root\n");
        return EINA_TRUE;
     }
   if (feedback)
     failed = ecore_thread_feedback_run(_thread_noop, NULL, _thread_count_end,
                                        _thread_count_cancel, NULL, EINA_FALSE);
   else
     failed = ecore_thread_run(_thread_noop, _thread_count_end,
                               _thread_count_cancel, NULL);
   setrlimit(RLIMIT_NPROC, &saved);
   return !failed && (_jobs_ended == 1) && (_jobs_cancelled == 1);
}

static Eina_Bool
_scenario_failed_start_unjoined_worker(void)
{
   return _unjoined_worker_check(EINA_FALSE);
}

static Eina_Bool
_scenario_failed_start_feedback_unjoined_worker(void)
{
   return _unjoined_worker_check(EINA_TRUE);
}

EFL_START_TEST(ecore_test_ecore_thread_failed_start_unjoined_worker)
{
   ck_assert_msg(_scenario_in_child(_scenario_failed_start_unjoined_worker, 10.0),
                 "ecore_thread_run(): hung, or ended or cancelled the job wrongly");
   ck_assert_msg(_scenario_in_child(_scenario_failed_start_feedback_unjoined_worker,
                                    10.0),
                 "ecore_thread_feedback_run(): hung, or ended or cancelled the job wrongly");
}
EFL_END_TEST
#endif

static int _cancel_pending = 0;

static void
_cancel_asks_pending(void *data EINA_UNUSED, Ecore_Thread *thread EINA_UNUSED)
{
   _jobs_cancelled++;
   _cancel_pending += ecore_thread_pending_get();
   _cancel_pending += ecore_thread_pending_feedback_get();
}

/* data is the limit to restore for the new job to get a thread, if any */
static void
_cancel_queues_job(void *data, Ecore_Thread *thread EINA_UNUSED)
{
   if (data) setrlimit(RLIMIT_NPROC, data);
   _jobs_cancelled++;
   ecore_thread_run(_thread_noop, _thread_count_end, _thread_count_cancel, NULL);
}

/* A job that fails to start has its cancel callback use Ecore_Thread. */
static Eina_Bool
_failed_start_cancel_check(Eina_Bool feedback, Ecore_Thread_Cb cancel, int ended)
{
   Ecore_Thread *failed;
   struct rlimit saved;

   _jobs_ended = 0;
   _jobs_cancelled = 0;
   if (!_nproc_limit_set(&saved))
     {
        fprintf(stderr, "ecore_test_ecore_thread_failed_start_cancel_uses_threads: "
                "skipped, RLIMIT_NPROC does not stop this user from starting "
                "a thread: run it as non-root\n");
        return EINA_TRUE;
     }
   if (feedback)
     failed = ecore_thread_feedback_run(_thread_noop, NULL, _thread_count_end,
                                        cancel, &saved, EINA_FALSE);
   else
     failed = ecore_thread_run(_thread_noop, _thread_count_end, cancel, &saved);
   setrlimit(RLIMIT_NPROC, &saved);
   return !failed && (_jobs_cancelled == 1) && (_cancel_pending == 0) &&
          _jobs_ended_wait(ended) && (_jobs_ended == ended);
}

static Eina_Bool
_scenario_failed_start_cancel_asks_pending(void)
{
   return _failed_start_cancel_check(EINA_FALSE, _cancel_asks_pending, 0);
}

static Eina_Bool
_scenario_failed_start_feedback_cancel_asks_pending(void)
{
   return _failed_start_cancel_check(EINA_TRUE, _cancel_asks_pending, 0);
}

static Eina_Bool
_scenario_failed_start_cancel_queues_job(void)
{
   return _failed_start_cancel_check(EINA_FALSE, _cancel_queues_job, 1);
}

static Eina_Bool
_scenario_failed_start_feedback_cancel_queues_job(void)
{
   return _failed_start_cancel_check(EINA_TRUE, _cancel_queues_job, 1);
}

EFL_START_TEST(ecore_test_ecore_thread_failed_start_cancel_uses_threads)
{
   ck_assert_msg(_scenario_in_child(_scenario_failed_start_cancel_asks_pending, 10.0),
                 "ecore_thread_run(), pending count from the cancel");
   ck_assert_msg(_scenario_in_child(_scenario_failed_start_feedback_cancel_asks_pending,
                                    10.0),
                 "ecore_thread_feedback_run(), pending count from the cancel");
   ck_assert_msg(_scenario_in_child(_scenario_failed_start_cancel_queues_job, 10.0),
                 "ecore_thread_run(), new job from the cancel");
   ck_assert_msg(_scenario_in_child(_scenario_failed_start_feedback_cancel_queues_job,
                                    10.0),
                 "ecore_thread_feedback_run(), new job from the cancel");
}
EFL_END_TEST

#ifndef __SANITIZE_ADDRESS__
/* Takes all the memory that malloc() can give, in a list for _memory_free().
 * The address space does not grow, and smaller and smaller blocks use up what
 * is already there. */
static void **
_memory_take(struct rlimit *saved)
{
   void **block, **taken = NULL;
   struct rlimit none;
   size_t size;

   if (getrlimit(RLIMIT_AS, saved)) return NULL;
   none = *saved;
   none.rlim_cur = 1;
   if (setrlimit(RLIMIT_AS, &none)) return NULL;
   for (size = 1024 * 1024; size >= sizeof(void *);
        size = (size > 2048) ? (size / 2) : (size - sizeof(void *)))
     {
        while ((block = malloc(size)))
          {
             *block = taken;
             taken = block;
          }
     }
   return taken;
}

static void
_memory_free(void **taken, const struct rlimit *saved)
{
   void **next;

   setrlimit(RLIMIT_AS, saved);
   for (; taken; taken = next)
     {
        next = *taken;
        free(taken);
     }
}

static int _busy_job_go = 0;

static void
_thread_wait_busy_go(void *data EINA_UNUSED, Ecore_Thread *thread EINA_UNUSED)
{
   while (!__atomic_load_n(&_busy_job_go, __ATOMIC_ACQUIRE))
     {
        usleep(1000);
     }
}

/* No memory for the job: it is cancelled, other jobs running or not. */
static Eina_Bool
_no_memory_cancel_check(Eina_Bool feedback, Eina_Bool busy)
{
   Ecore_Thread *failed;
   struct rlimit saved;
   void **taken;

   _jobs_ended = 0;
   _jobs_cancelled = 0;
   if (busy && !ecore_thread_run(_thread_wait_busy_go, _thread_count_end,
                                 _thread_count_end, NULL))
     return EINA_FALSE;
   taken = _memory_take(&saved);
   if (!taken) return EINA_FALSE;
   if (feedback)
     failed = ecore_thread_feedback_run(_thread_noop, NULL, _thread_count_end,
                                        _thread_count_cancel, NULL, EINA_FALSE);
   else
     failed = ecore_thread_run(_thread_noop, _thread_count_end,
                               _thread_count_cancel, NULL);
   _memory_free(taken, &saved);
   __atomic_store_n(&_busy_job_go, 1, __ATOMIC_RELEASE);
   return !failed && (_jobs_cancelled == 1) && _jobs_ended_wait(busy);
}

static Eina_Bool
_scenario_no_memory(void)
{
   return _no_memory_cancel_check(EINA_FALSE, EINA_FALSE);
}

static Eina_Bool
_scenario_no_memory_busy(void)
{
   return _no_memory_cancel_check(EINA_FALSE, EINA_TRUE);
}

static Eina_Bool
_scenario_no_memory_feedback(void)
{
   return _no_memory_cancel_check(EINA_TRUE, EINA_FALSE);
}

static Eina_Bool
_scenario_no_memory_feedback_busy(void)
{
   return _no_memory_cancel_check(EINA_TRUE, EINA_TRUE);
}

EFL_START_TEST(ecore_test_ecore_thread_no_memory_cancels)
{
   ck_assert_msg(_scenario_in_child(_scenario_no_memory, 10.0),
                 "ecore_thread_run()");
   ck_assert_msg(_scenario_in_child(_scenario_no_memory_busy, 10.0),
                 "ecore_thread_run(), a job running");
   ck_assert_msg(_scenario_in_child(_scenario_no_memory_feedback, 10.0),
                 "ecore_thread_feedback_run()");
   ck_assert_msg(_scenario_in_child(_scenario_no_memory_feedback_busy, 10.0),
                 "ecore_thread_feedback_run(), a job running");
}
EFL_END_TEST
#endif

/* The cancel callback of a job queues another one, three jobs in all. */
static void
_cancel_queues_next(void *data EINA_UNUSED, Ecore_Thread *thread EINA_UNUSED)
{
   if (++_jobs_cancelled < 3)
     ecore_thread_run(_thread_noop, _thread_count_end, _cancel_queues_next, NULL);
}

/* ecore_shutdown() leaves the only worker behind, in a job that does not
 * return: no worker is left for the jobs the cancel callbacks queue. */
static Eina_Bool
_scenario_shutdown_stuck_cancel_queues_job(void)
{
   int i;

   _jobs_ended = 0;
   _jobs_cancelled = 0;
   if (pipe(_stuck_fd)) return EINA_FALSE;
   if (pthread_key_create(&_stuck_key, _stuck_exit)) return EINA_FALSE;
   eina_log_print_cb_set(_log_count_errors, NULL);
   ecore_thread_max_set(1);
   if (!ecore_thread_run(_stuck_job, NULL, NULL, NULL)) return EINA_FALSE;
   for (i = 0; (i < 4000) && !__atomic_load_n(&_stuck_started, __ATOMIC_ACQUIRE); i++)
     {
        usleep(1000);
     }
   if (!__atomic_load_n(&_stuck_started, __ATOMIC_ACQUIRE)) return EINA_FALSE;
   if (!ecore_thread_run(_thread_noop, _thread_count_end, _cancel_queues_next,
                         NULL))
     return EINA_FALSE;
   if (ecore_shutdown() != 0) return EINA_FALSE;
   return (_stuck_errors == 1) && (_jobs_cancelled == 3) && (_jobs_ended == 0);
}

EFL_START_TEST(ecore_test_ecore_thread_shutdown_stuck_cancels_queued)
{
   ck_assert(_scenario_in_child(_scenario_shutdown_stuck_cancel_queues_job, 20.0));
}
EFL_END_TEST

static int _busy_job_started = 0;

static void
_thread_wait_cancelled(void *data EINA_UNUSED, Ecore_Thread *thread)
{
   __atomic_store_n(&_busy_job_started, 1, __ATOMIC_RELEASE);
   while (!ecore_thread_check(thread))
     {
        usleep(1000);
     }
}

/* ecore_shutdown() drops a job of each queue, the only worker being busy:
 * their cancel callbacks use Ecore_Thread, and a job they queue ends before
 * the shutdown returns. */
static Eina_Bool
_shutdown_cancel_check(Ecore_Thread_Cb cancel, int ended)
{
   int i, left;

   _jobs_ended = 0;
   _jobs_cancelled = 0;
   ecore_thread_max_set(1);
   if (!ecore_thread_run(_thread_wait_cancelled, NULL, NULL, NULL))
     return EINA_FALSE;
   for (i = 0;
        (i < 4000) && !__atomic_load_n(&_busy_job_started, __ATOMIC_ACQUIRE);
        i++)
     {
        usleep(1000);
     }
   if (!__atomic_load_n(&_busy_job_started, __ATOMIC_ACQUIRE))
     return EINA_FALSE;
   if (!ecore_thread_run(_thread_noop, _thread_count_end, cancel, NULL) ||
       !ecore_thread_feedback_run(_thread_noop, NULL, _thread_count_end,
                                  cancel, NULL, EINA_FALSE))
     return EINA_FALSE;
   do
     {
        left = ecore_shutdown();
     } while (left > 0);
   return (_jobs_cancelled == 2) && (_cancel_pending == 0) &&
          (_jobs_ended == ended);
}

static Eina_Bool
_scenario_shutdown_cancel_asks_pending(void)
{
   return _shutdown_cancel_check(_cancel_asks_pending, 0);
}

static Eina_Bool
_scenario_shutdown_cancel_queues_job(void)
{
   return _shutdown_cancel_check(_cancel_queues_job, 2);
}

EFL_START_TEST(ecore_test_ecore_thread_shutdown_cancel_uses_threads)
{
   ck_assert_msg(_scenario_in_child(_scenario_shutdown_cancel_asks_pending, 10.0),
                 "pending count from the cancel");
   ck_assert_msg(_scenario_in_child(_scenario_shutdown_cancel_queues_job, 10.0),
                 "new job from the cancel");
}
EFL_END_TEST
#endif
#endif

#ifndef _WIN32
#define FORK_WAKEUP_ROUNDS 10
#define FORK_WAKEUP_PENDING_MAX 1000

static int _fork_wakeup_stop = 0;
static int _fork_wakeup_fork_requested = 0;
static int _fork_wakeup_pending = 0;
static unsigned long _fork_wakeup_calls = 0;
static unsigned long _fork_wakeup_calls_at_fork = 0;
static pid_t _fork_wakeup_pid = 0;
static Eina_Bool _fork_wakeup_is_child = EINA_FALSE;
static int _fork_wakeup_pause = 0;
static int _fork_wakeup_paused = 0;

/* Reaps a child that ends by itself, and kills one that does not. */
static void
_fork_reap_ending(pid_t pid)
{
   int i;

   for (i = 0; i < 5000; i++)
     {
        if (waitpid(pid, NULL, WNOHANG) != 0) return;
        usleep(1000);
     }
   kill(pid, SIGKILL);
   waitpid(pid, NULL, 0);
}

static void
_fork_wakeup_count(void *data EINA_UNUSED)
{
   __atomic_sub_fetch(&_fork_wakeup_pending, 1, __ATOMIC_RELAXED);
   _fork_wakeup_calls++;
}

static Eina_Bool
_fork_wakeup_child_exit(void *data EINA_UNUSED)
{
   _exit(0);
   return EINA_FALSE;
}

/* Waits until the poster thread has acknowledged a change of the pause
 * request. */
static void
_fork_wakeup_pause_set(int pause)
{
   double end = ecore_time_get() + 2.0;

   __atomic_store_n(&_fork_wakeup_pause, pause, __ATOMIC_RELEASE);
   while ((__atomic_load_n(&_fork_wakeup_paused, __ATOMIC_ACQUIRE) != pause) &&
          (ecore_time_get() < end))
     {
        usleep(10);
     }
   ck_assert_int_eq(__atomic_load_n(&_fork_wakeup_paused, __ATOMIC_ACQUIRE),
                    pause);
}

/* A plain fork() from a callback of the pipe of thread-safe calls: the child
 * shares that pipe with the parent and must not read from it again. The fork
 * is made while the poster thread is paused outside of any EFL call, where it
 * holds no lock the child needs. */
static void
_fork_wakeup_fork(void *data EINA_UNUSED)
{
   pid_t pid;

   _fork_wakeup_pause_set(1);
   pid = fork();
   if (pid) _fork_wakeup_pause_set(0);
   if (pid == 0)
     {
        ecore_fork_reset();
        _fork_wakeup_is_child = EINA_TRUE;
        ecore_timer_add(0.05, _fork_wakeup_child_exit, NULL);
        return;
     }
   _fork_wakeup_pid = pid;
   _fork_wakeup_calls_at_fork = _fork_wakeup_calls;
}

static void *
_fork_wakeup_poster(void *data EINA_UNUSED)
{
   while (!__atomic_load_n(&_fork_wakeup_stop, __ATOMIC_RELAXED))
     {
        /* The call posted before the pause comes after the flush took the
         * batch being run: it makes sure a wakeup byte is in the pipe at
         * the fork, written by it or by an earlier post since the flush
         * took its batch. */
        if (__atomic_load_n(&_fork_wakeup_pause, __ATOMIC_ACQUIRE))
          {
             __atomic_add_fetch(&_fork_wakeup_pending, 1, __ATOMIC_RELAXED);
             ecore_main_loop_thread_safe_call_async(_fork_wakeup_count, NULL);
             __atomic_store_n(&_fork_wakeup_paused, 1, __ATOMIC_RELEASE);
             while (__atomic_load_n(&_fork_wakeup_pause, __ATOMIC_ACQUIRE))
               {
               }
             __atomic_store_n(&_fork_wakeup_paused, 0, __ATOMIC_RELEASE);
             continue;
          }
        if (__atomic_exchange_n(&_fork_wakeup_fork_requested, 0,
                                __ATOMIC_ACQ_REL))
          ecore_main_loop_thread_safe_call_async(_fork_wakeup_fork, NULL);
        if (__atomic_load_n(&_fork_wakeup_pending, __ATOMIC_RELAXED) <
            FORK_WAKEUP_PENDING_MAX)
          {
             __atomic_add_fetch(&_fork_wakeup_pending, 1, __ATOMIC_RELAXED);
             ecore_main_loop_thread_safe_call_async(_fork_wakeup_count, NULL);
          }
        usleep(20);
     }
   return NULL;
}

/* The child is inside the iteration it was forked from: it must run its
 * loop until its timer ends it, and never go back to the test. */
static void
_fork_wakeup_iterate(void)
{
   ecore_main_loop_iterate();
   if (_fork_wakeup_is_child) ecore_main_loop_begin();
}

static void
_fork_wakeup_iterate_until(unsigned long calls)
{
   double end = ecore_time_get() + 2.0;

   while ((_fork_wakeup_calls < calls) && (ecore_time_get() < end))
     {
        _fork_wakeup_iterate();
     }
}

static void
_fork_wakeup_iterate_until_forked(void)
{
   double end = ecore_time_get() + 2.0;

   while (!_fork_wakeup_pid && (ecore_time_get() < end))
     {
        _fork_wakeup_iterate();
     }
}

/* The calls a thread posts still reach the parent after a child forked from
 * the callback of a call returned from it. The child must not eat the
 * wakeups that are meant for the parent. The end of an Ecore_Thread is not
 * tried: its worker is still in EFL, posting its join, when the end callback
 * forks, and cannot be paused. */
EFL_START_TEST(ecore_test_fork_reset_keeps_parent_wakeups)
{
   pthread_t thread;
   int round;

   _fork_wakeup_stop = 0;
   _fork_wakeup_fork_requested = 0;
   _fork_wakeup_pending = 0;
   _fork_wakeup_calls = 0;
   _fork_wakeup_pause = 0;
   _fork_wakeup_paused = 0;
   ck_assert_int_eq(pthread_create(&thread, NULL, _fork_wakeup_poster, NULL), 0);
   _fork_wakeup_iterate_until(10);
   ck_assert_uint_ge(_fork_wakeup_calls, 10);

   for (round = 0; round < (2 * FORK_WAKEUP_ROUNDS); round++)
     {
        _fork_wakeup_pid = 0;
        __atomic_store_n(&_fork_wakeup_fork_requested, 1, __ATOMIC_RELEASE);
        _fork_wakeup_iterate_until_forked();
        ck_assert_int_gt(_fork_wakeup_pid, 0);
        _fork_reap_ending(_fork_wakeup_pid);
        _fork_wakeup_calls_at_fork = _fork_wakeup_calls;
        _fork_wakeup_iterate_until(_fork_wakeup_calls_at_fork + 50);
        ck_assert_msg(_fork_wakeup_calls >= (_fork_wakeup_calls_at_fork + 50),
                      "the calls of a thread stopped after fork %d", round);
     }

   __atomic_store_n(&_fork_wakeup_stop, 1, __ATOMIC_RELAXED);
   pthread_join(thread, NULL);
   ecore_main_loop_iterate();
}
EFL_END_TEST

#define FORK_READY_ROUNDS 20

static int _fork_ready_fds[2][2];
static unsigned long _fork_ready_got = 0;
static pid_t _fork_ready_pid = 0;
static Eina_Bool _fork_ready_forked = EINA_FALSE;
static Eina_Bool _fork_ready_is_child = EINA_FALSE;

/* The child leaves when the handlers that were ready in the iteration it was
 * forked in have been walked, before it looks at its descriptors again: what
 * it finds ready after that is its own business. */
static Eina_Bool
_fork_ready_child_exit(void *data EINA_UNUSED)
{
   _exit(0);
   return ECORE_CALLBACK_CANCEL;
}

/* Whichever handler the loop calls first forks, the other must be left to the
 * parent. */
static Eina_Bool
_fork_ready_read(void *data, Ecore_Fd_Handler *fdh EINA_UNUSED)
{
   int *fds = data;
   char c;

   if (!_fork_ready_forked)
     {
        pid_t pid;

        _fork_ready_forked = EINA_TRUE;
        pid = fork();
        if (pid == 0)
          {
             ecore_fork_reset();
             _fork_ready_is_child = EINA_TRUE;
             ecore_idle_enterer_add(_fork_ready_child_exit, NULL);
             ecore_timer_add(0.05, _fork_ready_child_exit, NULL);
             return ECORE_CALLBACK_RENEW;
          }
        _fork_ready_pid = pid;
        /* The parent has work to do before it reads. */
        usleep(20000);
     }
   while (read(fds[0], &c, 1) == 1)
     {
        if (!_fork_ready_is_child) _fork_ready_got++;
     }
   return ECORE_CALLBACK_RENEW;
}

/* A byte for the parent is ready on two descriptors in the same iteration of
 * the loop, and the handler called first forks. The child goes on walking the
 * handlers of that iteration and must not call the other one: it belongs to
 * the parent. */
EFL_START_TEST(ecore_test_fork_reset_keeps_ready_handlers)
{
   Ecore_Fd_Handler *handlers[2];
   unsigned long sent = 0;
   int round, i;

   for (i = 0; i < 2; i++)
     {
        ck_assert_int_eq(pipe(_fork_ready_fds[i]), 0);
        fcntl(_fork_ready_fds[i][0], F_SETFL, O_NONBLOCK);
        handlers[i] = ecore_main_fd_handler_add(_fork_ready_fds[i][0],
                                                ECORE_FD_READ,
                                                _fork_ready_read,
                                                _fork_ready_fds[i], NULL, NULL);
        ck_assert_ptr_ne(handlers[i], NULL);
     }
   _fork_ready_got = 0;
   _fork_ready_is_child = EINA_FALSE;

   for (round = 0; round < FORK_READY_ROUNDS; round++)
     {
        _fork_ready_pid = 0;
        _fork_ready_forked = EINA_FALSE;
        for (i = 0; i < 2; i++)
          {
             ck_assert_int_eq(write(_fork_ready_fds[i][1], "x", 1), 1);
          }
        sent += 2;
        ecore_main_loop_iterate();
        if (_fork_ready_is_child) ecore_main_loop_begin();
        ck_assert_int_gt(_fork_ready_pid, 0);
        _fork_reap_ending(_fork_ready_pid);
        ck_assert_msg(_fork_ready_got == sent,
                      "the parent lost a byte in round %d", round);
     }

   for (i = 0; i < 2; i++)
     {
        ecore_main_fd_handler_del(handlers[i]);
        close(_fork_ready_fds[i][0]);
        close(_fork_ready_fds[i][1]);
     }
}
EFL_END_TEST
#endif

#ifndef _WIN32
/* What a child proves: a timer and a call a thread posts to its main loop
 * both run, and rebuilding its loop did not log that it found its epoll set
 * gone. It ends at once when it has proved it, or when it gave up: it was
 * forked from inside the loop of the test, which it must not return to. */
typedef struct
{
   int fd;
   Eina_Bool timer_ran;
   Eina_Bool call_ran;
   Eina_Bool reinit_logged;
} Fork_Child;

static Fork_Child _fork_child;

static void
_fork_child_verdict(Eina_Bool ok)
{
   efl_test_fork_verdict_write(_fork_child.fd, ok);
}

static void
_fork_child_done_check(void)
{
   if (!_fork_child.timer_ran || !_fork_child.call_ran) return;
   _fork_child_verdict(!_fork_child.reinit_logged);
}

static Eina_Bool
_fork_child_timer(void *data EINA_UNUSED)
{
   _fork_child.timer_ran = EINA_TRUE;
   _fork_child_done_check();
   return EINA_FALSE;
}

static Eina_Bool
_fork_child_gave_up(void *data EINA_UNUSED)
{
   _fork_child_verdict(EINA_FALSE);
   return EINA_FALSE;
}

static void
_fork_child_call(void *data EINA_UNUSED)
{
   _fork_child.call_ran = EINA_TRUE;
   _fork_child_done_check();
}

static void *
_fork_child_poster(void *data EINA_UNUSED)
{
   ecore_main_loop_thread_safe_call_async(_fork_child_call, NULL);
   return NULL;
}

static void
_fork_child_log(const Eina_Log_Domain *domain EINA_UNUSED,
                Eina_Log_Level level EINA_UNUSED,
                const char *file EINA_UNUSED, const char *fnc EINA_UNUSED,
                int line EINA_UNUSED, const char *fmt, void *data EINA_UNUSED,
                va_list args EINA_UNUSED)
{
   if (strstr(fmt, "reinit")) _fork_child.reinit_logged = EINA_TRUE;
}

static pid_t _fork_reset_pid = 0;
static int _fork_reset_fds[2];

/* A plain fork() from a callback of the main loop, and ecore_fork_reset() in
 * the child, which goes on in that callback: its loop must run on. */
static void
_fork_reset_in_callback(void)
{
   pthread_t thread;

   _fork_reset_pid = fork();
   if (_fork_reset_pid == 0)
     {
        eina_log_print_cb_set(_fork_child_log, NULL);
        eina_log_domain_level_set("ecore", EINA_LOG_LEVEL_WARN);
        ecore_fork_reset();
        close(_fork_reset_fds[0]);
        _fork_child.fd = _fork_reset_fds[1];
        ecore_timer_add(0.01, _fork_child_timer, NULL);
        ecore_timer_add(2.0, _fork_child_gave_up, NULL);
        if (pthread_create(&thread, NULL, _fork_child_poster, NULL) != 0)
          _exit(1);
        return;
     }
   ecore_main_loop_quit();
}

static void
_fork_reset_call(void *data EINA_UNUSED)
{
   _fork_reset_in_callback();
}

static void *
_fork_reset_poster(void *data EINA_UNUSED)
{
   ecore_main_loop_thread_safe_call_async(_fork_reset_call, NULL);
   return NULL;
}

static void
_fork_reset_run(void)
{
   Ecore_Timer *timer;
   pthread_t thread;
   Eina_Bool ok;

   _fork_reset_pid = -1;
   ck_assert_int_eq(pipe(_fork_reset_fds), 0);
   fcntl(_fork_reset_fds[0], F_SETFL, O_NONBLOCK);
   ck_assert_int_eq(pthread_create(&thread, NULL, _fork_reset_poster, NULL), 0);
   pthread_join(thread, NULL);
   timer = ecore_timer_add(5.0, _quit_cb, NULL);
   ecore_main_loop_begin();
   ecore_timer_del(timer);
   ck_assert_int_gt(_fork_reset_pid, 0);
   close(_fork_reset_fds[1]);
   ok = efl_test_fork_verdict_read(_fork_reset_fds[0]);
   close(_fork_reset_fds[0]);
   if (!ok) kill(_fork_reset_pid, SIGKILL);
   waitpid(_fork_reset_pid, NULL, 0);
   ck_assert_msg(ok, "child forked from a thread-safe call failed");
}

/* The pipe of the thread-safe calls is read by the callback that forks, and
 * the deletion of that pipe, which ecore_fork_reset() replaces, is deferred
 * until the callback returns. The child must still rebuild its epoll set
 * before that, or it never hears from the new pipe. Only from a thread-safe
 * call: the worker of an Ecore_Thread is still in EFL when its end callback
 * forks, and forking while a thread of EFL works is not supported. */
EFL_START_TEST(ecore_test_fork_reset_in_loop_callback)
{
   _fork_child = (Fork_Child){ -1, EINA_FALSE, EINA_FALSE, EINA_FALSE };
   _fork_reset_run();
}
EFL_END_TEST

static int _fork_batch_fds[2];
static pid_t _fork_batch_pid = 0;
static pthread_t _fork_batch_threads[2];
static int _fork_batch_threads_count = 0;
static int _fork_batch_done = 0;
static int _fork_batch_behind_ran = 0;
#ifdef __linux__
static int _fork_batch_tid = 0;
#endif

/* Each poster tells its thread id, posts its calls and waits for the main
 * loop: it sleeps nowhere before its calls are queued. */
static void
_fork_batch_poster_started(void)
{
#ifdef __linux__
   __atomic_store_n(&_fork_batch_tid, (int)syscall(SYS_gettid),
                    __ATOMIC_RELEASE);
#endif
}

/* Starts a poster and returns once it waits: its calls are then queued, and
 * the loop, held here, runs them in one batch. */
static void
_fork_batch_poster_start(void *(*poster)(void *))
{
#ifdef __linux__
   int tid;

   __atomic_store_n(&_fork_batch_tid, 0, __ATOMIC_RELEASE);
#endif
   ck_assert_int_eq(pthread_create(&_fork_batch_threads
                                   [_fork_batch_threads_count++],
                                   NULL, poster, NULL), 0);
#ifdef __linux__
   while (!(tid = __atomic_load_n(&_fork_batch_tid, __ATOMIC_ACQUIRE)))
     {
        usleep(100);
     }
   ck_assert(efl_test_thread_sleep_wait(tid));
#else
   usleep(100000);
#endif
}

static Eina_Bool
_fork_batch_child_alive(void *data EINA_UNUSED)
{
   _fork_child_verdict(__atomic_load_n(&_fork_batch_behind_ran,
                                       __ATOMIC_ACQUIRE));
   return ECORE_CALLBACK_CANCEL;
}

static void
_fork_batch_fork(void *data EINA_UNUSED)
{
   _fork_batch_pid = fork();
   if (_fork_batch_pid == 0)
     {
        ecore_fork_reset();
        close(_fork_batch_fds[0]);
        _fork_child.fd = _fork_batch_fds[1];
        ecore_timer_add(0.01, _fork_batch_child_alive, NULL);
        ecore_timer_add(2.0, _fork_child_gave_up, NULL);
     }
}

static void
_fork_batch_behind(void *data EINA_UNUSED)
{
   __atomic_store_n(&_fork_batch_behind_ran, 1, __ATOMIC_RELEASE);
}

static void
_fork_batch_main_loop_take(void)
{
   ecore_thread_main_loop_begin();
   ecore_thread_main_loop_end();
   __atomic_add_fetch(&_fork_batch_done, 1, __ATOMIC_RELEASE);
}

/* Runs the loop until the threads that busy starts are done with their calls,
 * one of which forks, and gets the verdict of the child. */
static Eina_Bool
_fork_batch_run(Ecore_Task_Cb busy, int threads)
{
   double end = ecore_time_get() + 5.0;
   Eina_Bool ok;
   int i;

   _fork_child = (Fork_Child){ -1, EINA_FALSE, EINA_FALSE, EINA_FALSE };
   _fork_batch_pid = 0;
   _fork_batch_threads_count = 0;
   __atomic_store_n(&_fork_batch_done, 0, __ATOMIC_RELEASE);
   __atomic_store_n(&_fork_batch_behind_ran, 0, __ATOMIC_RELEASE);
   ck_assert_int_eq(pipe(_fork_batch_fds), 0);
   fcntl(_fork_batch_fds[0], F_SETFL, O_NONBLOCK);
   ck_assert(!!ecore_timer_add(0.0, busy, NULL));
   while ((__atomic_load_n(&_fork_batch_done, __ATOMIC_ACQUIRE) < threads) &&
          (ecore_time_get() < end))
     {
        ecore_main_loop_iterate();
        if (_fork_child.fd >= 0) ecore_main_loop_begin();
     }
   for (i = 0; i < _fork_batch_threads_count; i++)
     {
        pthread_join(_fork_batch_threads[i], NULL);
     }
   ck_assert_int_gt(_fork_batch_pid, 0);
   close(_fork_batch_fds[1]);
   ok = efl_test_fork_verdict_read(_fork_batch_fds[0]);
   close(_fork_batch_fds[0]);
   if (!ok) kill(_fork_batch_pid, SIGKILL);
   waitpid(_fork_batch_pid, NULL, 0);
   return ok;
}

static void *
_fork_batch_async_poster(void *data EINA_UNUSED)
{
   _fork_batch_poster_started();
   ecore_main_loop_thread_safe_call_async(_fork_batch_fork, NULL);
   ecore_main_loop_thread_safe_call_async(_fork_batch_behind, NULL);
   _fork_batch_main_loop_take();
   return NULL;
}

static Eina_Bool
_fork_batch_async(void *data EINA_UNUSED)
{
   _fork_batch_poster_start(_fork_batch_async_poster);
   return ECORE_CALLBACK_CANCEL;
}

/* A thread posts a call that forks and, right behind it, another call and a
 * request for the main loop: all are in the batch of calls the loop is
 * running when it forks. The child has no thread that waits for the main
 * loop: it must run the call, and not wait for that thread. */
EFL_START_TEST(ecore_test_fork_reset_drops_waiting_calls_of_batch)
{
   ck_assert_msg(_fork_batch_run(_fork_batch_async, 1),
                 "the child did not run on with the calls of its batch");
}
EFL_END_TEST

static void *
_fork_batch_sync_call(void *data)
{
   _fork_batch_fork(NULL);
   return data;
}

static void *
_fork_batch_sync_poster(void *data EINA_UNUSED)
{
   _fork_batch_poster_started();
   ecore_main_loop_thread_safe_call_sync(_fork_batch_sync_call, NULL);
   __atomic_add_fetch(&_fork_batch_done, 1, __ATOMIC_RELEASE);
   return NULL;
}

static void *
_fork_batch_behind_poster(void *data EINA_UNUSED)
{
   _fork_batch_poster_started();
   ecore_main_loop_thread_safe_call_async(_fork_batch_behind, NULL);
   _fork_batch_main_loop_take();
   return NULL;
}

static Eina_Bool
_fork_batch_sync(void *data EINA_UNUSED)
{
   _fork_batch_poster_start(_fork_batch_sync_poster);
   _fork_batch_poster_start(_fork_batch_behind_poster);
   return ECORE_CALLBACK_CANCEL;
}

/* The same, with a sync call that forks: its thread is not in the child
 * either, but it is the call the flush is running, which goes on with it.
 * Dropping it like the others would skip the call behind it. */
EFL_START_TEST(ecore_test_fork_reset_in_sync_call)
{
   ck_assert_msg(_fork_batch_run(_fork_batch_sync, 2),
                 "the child did not run the call behind the sync call");
}
EFL_END_TEST
#endif

#ifndef _WIN32
static char _fork_order[3];
static int _fork_order_count;

static void
_fork_order_note(void *data)
{
   if (_fork_order_count < 2)
     _fork_order[_fork_order_count++] = *(const char *)data;
}

/* The prepended callback runs first, even though it was added last. */
EFL_START_TEST(ecore_test_fork_reset_callback_prepend)
{
   int fds[2];
   pid_t pid;
   Eina_Bool ok;

   ck_assert(ecore_fork_reset_callback_add(_fork_order_note, "a"));
   ck_assert(ecore_fork_reset_callback_prepend(_fork_order_note, "b"));
   ck_assert_int_eq(pipe(fds), 0);
   fcntl(fds[0], F_SETFL, O_NONBLOCK);
   pid = fork();
   if (pid == 0)
     {
        ecore_fork_reset();
        efl_test_fork_verdict_write(fds[1], !strcmp(_fork_order, "ba"));
     }
   ck_assert_int_gt(pid, 0);
   close(fds[1]);
   ok = efl_test_fork_verdict_read(fds[0]);
   close(fds[0]);
   if (!ok) kill(pid, SIGKILL);
   waitpid(pid, NULL, 0);
   ecore_fork_reset_callback_del(_fork_order_note, "a");
   ecore_fork_reset_callback_del(_fork_order_note, "b");
   ck_assert_msg(ok, "the prepended callback did not run first");
}
EFL_END_TEST

static int _late_resets;

static void
_late_reset_cb(void *data EINA_UNUSED)
{
   _late_resets++;
}

static void
_adding_reset_cb(void *data EINA_UNUSED)
{
   ecore_fork_reset_callback_add(_late_reset_cb, NULL);
}

/* A callback that a reset callback adds is for what was made after the fork:
 * that reset does not call it. */
EFL_START_TEST(ecore_test_ecore_fork_reset_callback_added_by_one)
{
   int status = -1;
   pid_t child;

   ck_assert(ecore_fork_reset_callback_add(_adding_reset_cb, NULL));
   child = fork();
   ck_assert_int_ge(child, 0);
   if (!child)
     {
        ecore_fork_reset();
        _exit(_late_resets);
     }
   ck_assert_int_eq(waitpid(child, &status, 0), child);
   ck_assert(WIFEXITED(status));
   ck_assert_int_eq(WEXITSTATUS(status), 0);
   ecore_fork_reset_callback_del(_adding_reset_cb, NULL);
}
EFL_END_TEST
#endif

static void
_thread_until_cancelled(void *data, Ecore_Thread *thread EINA_UNUSED)
{
   int *ran_to_end = data;
   double end = ecore_time_get() + 0.5;

   eina_thread_cancellable_set(EINA_TRUE, NULL);
   while (ecore_time_get() < end)
     {
        eina_thread_cancel_checkpoint();
        usleep(100);
     }
   *ran_to_end = 1;
}

/* A cancellable job is cancelled at any point of its start: the delays spread
 * the cancels over it. */
EFL_START_TEST(ecore_test_ecore_thread_cancel_while_starting)
{
   int ran_to_end = 0;
   int i;

   for (i = 0; i < 4000; i++)
     {
        Ecore_Thread *thread;
        double start;

        thread = ecore_thread_run(_thread_until_cancelled, NULL, NULL, &ran_to_end);
        start = ecore_time_get() + ((i % 1000) / 2000000.0);
        while (ecore_time_get() < start)
          {
          }
        if (!ecore_thread_cancel(thread))
          ck_assert(ecore_thread_wait(thread, 10.0));
        ck_assert_msg(!ran_to_end, "job %d was not cancelled", i);
     }
}
EFL_END_TEST

void ecore_test_ecore(TCase *tc)
{
#ifndef _WIN32
   tcase_add_test(tc, ecore_test_ecore_fork_reset_callback_added_by_one);
   tcase_add_test(tc, ecore_test_ecore_signal_handlers_onstack);
   tcase_add_test(tc, ecore_test_ecore_signal_handler_keeps_errno);
   tcase_add_test(tc, ecore_test_ecore_thread_safe_call_sync_fork_reset);
# ifdef __GLIBC__
   tcase_add_test(tc, ecore_test_ecore_thread_fork_reset);
   tcase_add_test(tc, ecore_test_ecore_thread_failed_start_job_taken);
   tcase_add_test(tc, ecore_test_ecore_thread_leaving_worker_keeps_job);
   tcase_add_test(tc, ecore_test_ecore_thread_shutdown_waits_for_workers);
   tcase_add_test(tc, ecore_test_ecore_thread_shutdown_leaves_stuck_job);
   tcase_add_test(tc, ecore_test_ecore_thread_shutdown_leaves_stuck_direct_job);
   tcase_add_test(tc, ecore_test_ecore_thread_shutdown_leaves_stuck_job_wakes_early);
   tcase_add_test(tc, ecore_test_ecore_thread_shutdown_leaves_stuck_direct_job_wakes_early);
   tcase_add_test(tc, ecore_test_ecore_thread_fork_in_feedback_post);
   tcase_add_test(tc, ecore_test_ecore_thread_failed_start_recycles_worker);
#  ifdef __linux__
   tcase_add_test(tc, ecore_test_ecore_thread_failed_start_unjoined_worker);
#  endif
   tcase_add_test(tc, ecore_test_ecore_thread_failed_start_cancel_uses_threads);
   tcase_add_test(tc, ecore_test_ecore_thread_shutdown_cancel_uses_threads);
#  ifndef __SANITIZE_ADDRESS__
   tcase_add_test(tc, ecore_test_ecore_thread_no_memory_cancels);
#  endif
   tcase_add_test(tc, ecore_test_ecore_thread_shutdown_stuck_cancels_queued);
# endif
   tcase_add_test(tc, ecore_test_ecore_thread_run_retry_flush);
   tcase_add_test(tc, ecore_test_fork_reset_keeps_parent_wakeups);
   tcase_add_test(tc, ecore_test_fork_reset_keeps_ready_handlers);
   tcase_add_test(tc, ecore_test_fork_reset_in_loop_callback);
   tcase_add_test(tc, ecore_test_fork_reset_drops_waiting_calls_of_batch);
   tcase_add_test(tc, ecore_test_fork_reset_in_sync_call);
   tcase_add_test(tc, ecore_test_fork_reset_callback_prepend);
#endif
   tcase_add_test(tc, ecore_test_ecore_thread_cancel_while_starting);
   tcase_add_test(tc, ecore_test_ecore_init);
   tcase_add_test(tc, ecore_test_ecore_main_loop);
   tcase_add_test(tc, ecore_test_ecore_main_loop_fd_handler);
   tcase_add_test(tc, ecore_test_ecore_main_loop_fd_handler_read_to_end);
   tcase_add_test(tc, ecore_test_ecore_main_loop_fd_handler_end_wakes);
   tcase_add_test(tc, ecore_test_ecore_main_loop_fd_handler_all_ready);
#ifdef _WIN32
   tcase_add_test(tc, ecore_test_ecore_main_loop_win32_handler_rearm);
   tcase_add_test(tc, ecore_test_ecore_main_loop_win32_fd_handler_accept);
#endif
#ifndef _WIN32
   tcase_add_test(tc, ecore_test_ecore_main_loop_fd_handler_high_pipe);
   tcase_add_test(tc, ecore_test_ecore_main_loop_fd_handler_high_file);
   tcase_add_test(tc, ecore_test_ecore_main_loop_fd_handler_high_hook);
#endif
   tcase_add_test(tc, ecore_test_ecore_main_loop_fd_handler_valid_flags);
   tcase_add_test(tc, ecore_test_ecore_main_loop_fd_handler_activate_modify);
   tcase_add_test(tc, ecore_test_ecore_main_loop_fd_handler_prepare_null_del);
   tcase_add_test(tc, ecore_test_ecore_main_loop_fd_handler_prepare_del_next);
   tcase_add_test(tc, ecore_test_ecore_main_loop_fd_handler_prepare_nested);
   tcase_add_test(tc, ecore_test_ecore_main_loop_event);
   tcase_add_test(tc, ecore_test_ecore_main_loop_event_flush_before_delivery);
   tcase_add_test(tc, ecore_test_ecore_main_loop_event_del_before_delivery);
   tcase_add_test(tc, ecore_test_ecore_exe_kill);
   tcase_add_test(tc, ecore_test_ecore_exe_terminate);
#ifndef _WIN32
   tcase_add_test(tc, ecore_test_ecore_exe_freed_before_exit_event);
   tcase_add_test(tc, ecore_test_ecore_exe_killed_before_exit_event);
#endif
#if 0
   tcase_add_test(tc, ecore_test_ecore_main_loop_timer_inner);
   tcase_add_test(tc, ecore_test_ecore_main_loop_event_recursive);
#endif
   tcase_add_test(tc, ecore_test_ecore_app);
}
