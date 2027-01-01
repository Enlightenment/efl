#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#define EFL_IO_READER_PROTECTED 1
#define EFL_IO_WRITER_PROTECTED 1
#define EFL_IO_CLOSER_PROTECTED 1

#include <Ecore.h>

#include "ecore_private.h"

#ifdef _WIN32
# include <errno.h>
# include <signal.h>
# include "efl_exe_win32_private.h"
/* exit_signal has the numbers of the other systems */
# ifndef SIGQUIT
#  define SIGQUIT 3
# endif
# ifndef SIGKILL
#  define SIGKILL 9
# endif
#else
# include <sys/time.h>
# include <sys/resource.h>
# include <stdlib.h>
# include <stdio.h>
# include <string.h>
# include <errno.h>
# include <sys/types.h>
# include <unistd.h>
# include <fcntl.h>
# include <signal.h>
# include <sys/socket.h>
# ifdef HAVE_PRCTL
#  include <sys/prctl.h>
# elif defined(HAVE_PROCCTL)
#  include <sys/procctl.h>
# endif
#ifdef HAVE_SYS_WAIT_H
#  include <sys/wait.h>
# endif
# ifndef HAVE_CLEARENV
#  if defined (__FreeBSD__) || defined (__OpenBSD__) || defined(__NetBSD__)
#   include <dlfcn.h>
static char ***_dl_environ;
#  else
extern char **environ;
#  endif
# endif
#endif

#define MY_CLASS EFL_EXE_CLASS

typedef struct _Efl_Exe_Data Efl_Exe_Data;

struct _Efl_Exe_Data
{
   Efl_Core_Env *env;
   int exit_signal;
   Efl_Exe_Flags flags;
#ifdef _WIN32
   Eo *exit_handler;
   HANDLE process;
   int pid;
   int ended_by; // the signal that ended it, 0 if it ends by itself
   struct {
      Efl_Exe_Win32_Pipe *in, *out;
      Eo *in_handler, *out_handler; // only while there is something to wait for
      Eina_Bool can_read : 1;
      Eina_Bool eos_read : 1;
      Eina_Bool can_write : 1;
   } fd;
#else
   Eo *exit_handler;
   pid_t pid;
   struct {
      int in, out, exited_read, exited_write;
      Eo *in_handler, *out_handler;
      Eina_Bool can_read : 1;
      Eina_Bool eos_read : 1;
      Eina_Bool can_write : 1;
   } fd;
#endif
   Eina_Bool exit_called : 1;
   Eina_Bool exit_signalled : 1;
   Eina_Bool run : 1;
   Eina_Bool close_on_exec : 1;
   Eina_Bool close_on_invalidate : 1;
};

//////////////////////////////////////////////////////////////////////////

#ifdef _WIN32
static const DWORD primap[EFL_TASK_PRIORITY_ULTRA + 1] =
{
   NORMAL_PRIORITY_CLASS, // EFL_TASK_PRIORITY_NORMAL
   IDLE_PRIORITY_CLASS, // EFL_TASK_PRIORITY_BACKGROUND
   BELOW_NORMAL_PRIORITY_CLASS, // EFL_TASK_PRIORITY_LOW
   ABOVE_NORMAL_PRIORITY_CLASS, // EFL_TASK_PRIORITY_HIGH
   HIGH_PRIORITY_CLASS // EFL_TASK_PRIORITY_ULTRA
};

static void
_handle_watch(Eo *obj, Eo **handler, HANDLE handle, Efl_Event_Cb cb)
{
   if (*handler) return;
   *handler = efl_add(EFL_LOOP_HANDLER_CLASS, obj,
                      efl_loop_handler_win32_set(efl_added, handle),
                      efl_event_callback_add
                        (efl_added, EFL_LOOP_HANDLER_EVENT_READ, cb, obj));
}

static void
_handle_unwatch(Eo **handler)
{
   if (*handler) efl_del(*handler);
   *handler = NULL;
}

static void
_in_close(Efl_Exe_Data *pd)
{
   _handle_unwatch(&pd->fd.in_handler);
   _efl_exe_win32_pipe_free(pd->fd.in);
   pd->fd.in = NULL;
}

static void
_out_close(Efl_Exe_Data *pd)
{
   _handle_unwatch(&pd->fd.out_handler);
   _efl_exe_win32_pipe_free(pd->fd.out);
   pd->fd.out = NULL;
}

static void
_process_close(Efl_Exe_Data *pd)
{
   _handle_unwatch(&pd->exit_handler);
   if (pd->process) CloseHandle(pd->process);
   pd->process = NULL;
}

static void
_exe_exit_eval(Eo *obj, Efl_Exe_Data *pd)
{
   if ((!pd->run) || pd->fd.out || pd->process || pd->exit_called) return;
   pd->exit_called = EINA_TRUE;
   efl_event_callback_call(obj, EFL_TASK_EVENT_EXIT, NULL);
   efl_del(obj);
}

static void
_cb_exe_exit(void *data, const Efl_Event *event EINA_UNUSED)
{
   Eo *obj = data;
   Efl_Exe_Data *pd = efl_data_scope_get(obj, MY_CLASS);
   Efl_Task_Data *td = efl_data_scope_get(obj, EFL_TASK_CLASS);
   DWORD exit_code = -1;

   GetExitCodeProcess(pd->process, &exit_code);
   td->exited = EINA_TRUE;
   td->exit_code = pd->ended_by ? -1 : (int)exit_code;
   if (pd->ended_by) pd->exit_signal = pd->ended_by;
   _process_close(pd);
   _exe_exit_eval(obj, pd);
}

static void
_cb_exe_out(void *data, const Efl_Event *event EINA_UNUSED)
{
   Eo *obj = data;
   Efl_Exe_Data *pd = efl_data_scope_get(obj, MY_CLASS);

   _handle_unwatch(&pd->fd.out_handler);
   efl_io_reader_can_read_set(obj, EINA_TRUE);
}

static void
_cb_exe_in(void *data, const Efl_Event *event EINA_UNUSED)
{
   Eo *obj = data;
   Efl_Exe_Data *pd = efl_data_scope_get(obj, MY_CLASS);

   _handle_unwatch(&pd->fd.in_handler);
   efl_io_writer_can_write_set(obj, EINA_TRUE);
}

static void
_process_end(Efl_Exe_Data *pd, int sig)
{
   if (!pd->process) return;
   pd->exit_signalled = EINA_TRUE;
   /* a program with windows gets to save its work, as with a signal */
   if ((sig != SIGKILL) && _efl_exe_win32_windows_close(pd->pid)) return;
   /* fails if it ended by itself in the meantime */
   if (TerminateProcess(pd->process, 128 + sig)) pd->ended_by = sig;
}
#else
static const signed char primap[EFL_TASK_PRIORITY_ULTRA + 1] =
{
   10, // EFL_TASK_PRIORITY_NORMAL
   19, // EFL_TASK_PRIORITY_BACKGROUND
   15, // EFL_TASK_PRIORITY_LOW
    5, // EFL_TASK_PRIORITY_HIGH
    0  // EFL_TASK_PRIORITY_ULTRA
};

static void
_close_fds(Efl_Exe_Data *pd)
{
   if (pd->fd.in >= 0) close(pd->fd.in);
   if (pd->fd.out >= 0) close(pd->fd.out);
   if (pd->fd.exited_read >= 0) close(pd->fd.exited_read);
   if (pd->fd.exited_write >= 0) close(pd->fd.exited_write);
   pd->fd.in = -1;
   pd->fd.out = -1;
   pd->fd.exited_read = -1;
   pd->fd.exited_write = -1;
}

static void
_exec(const char *cmd, Efl_Exe_Flags flags, Efl_Task_Flags task_flags)
{
   char use_sh = 1, *buf = NULL, **args = NULL;

   // Try to avoid wrapping the exe call with /bin/sh -c.
   // We conservatively search for certain shell meta characters,
   // If we don't find them, we can call the exe directly.
   if (!strpbrk(cmd, "|&;<>()$\\\"'*?#"))
     {
        char *token, pre_command = 1;
        int num_tokens = 0, len;

        len = strlen(cmd);
        buf = alloca(len + 1);
        strcpy(buf, cmd);
        buf[len] = 0;

        token = strtok(buf, " \t\n\v");
        while (token)
          {
             if (token[0] == '~') break;
             if (pre_command)
               {
                  if (token[0] == '[') break;
                  if (strchr(token, '=')) break;
                  else pre_command = 0;
               }
             num_tokens++;
             token = strtok(NULL, " \t\n\v");
          }
        if ((!token) && (num_tokens))
          {
             int i = 0;

             len = strlen(cmd);
             buf = alloca(len + 1);
             strcpy(buf, cmd);
             buf[len] = 0;

             token = strtok(buf, " \t\n\v");
             use_sh = 0;
             args = alloca((num_tokens + 1) * sizeof(char *));
             for (i = 0; i < num_tokens; i++)
               {
                  if (token) args[i] = token;
                  token = strtok(NULL, " \t\n\v");
               }
             args[num_tokens] = NULL;
          }
     }
# ifdef HAVE_PRCTL
   if (task_flags & EFL_TASK_FLAGS_EXIT_WITH_PARENT)
     prctl(PR_SET_PDEATHSIG, SIGTERM);
#elif defined(HAVE_PROCCTL)
   if (task_flags & EFL_TASK_FLAGS_EXIT_WITH_PARENT)
     {
        int sig = SIGTERM;
        procctl(P_PID, 0, PROC_PDEATHSIG_CTL, &sig);
     }
#endif

   if (flags & EFL_EXE_FLAGS_GROUP_LEADER) setsid();
   if (use_sh) // We have to use a shell to run this.
     {
        errno = 0;
        execl("/bin/sh", "/bin/sh", "-c", cmd, NULL);
     }
   else
     { // We can run this directly.
        if (!args)
          {
             ERR("arg[0] is NULL!");
             return;
          }
        errno = 0;
        if (args[0]) execvp(args[0], args);
     }
}

static void
_exe_exit_eval(Eo *obj, Efl_Exe_Data *pd)
{
   if ((pd->fd.out == -1) && /*(pd->fd.in == -1) &&*/
       (pd->fd.exited_read == -1) && (!pd->exit_called))
     {
        pd->exit_called = EINA_TRUE;
        efl_event_callback_call(obj, EFL_TASK_EVENT_EXIT, NULL);
        efl_del(obj);
     }
}

static void
_cb_exe_exit_read(void *data, const Efl_Event *event EINA_UNUSED)
{
   Eo *obj = data;
   Efl_Exe_Data *pd = efl_data_scope_get(obj, MY_CLASS);
   Ecore_Signal_Pid_Info pinfo;

   if (!pd) return;
   if (read(pd->fd.exited_read, &pinfo, sizeof(Ecore_Signal_Pid_Info)) ==
       sizeof(Ecore_Signal_Pid_Info))
     {
        Efl_Task_Data *td = efl_data_scope_get(obj, EFL_TASK_CLASS);
        if (td)
          {
             td->exited = EINA_TRUE;
             td->exit_code = pinfo.exit_code;
             pd->exit_signal = pinfo.exit_signal;
          }
     }
   // we don't need this fd and handler anymore now we code exit status
   close(pd->fd.exited_read);
   pd->fd.exited_read = -1;
   efl_del(pd->exit_handler);
   pd->exit_handler = NULL;
   _exe_exit_eval(obj, pd);
   // XXX: autodel of object here is the sensible easy thing to do in C
   // because then you can just run exe's and not have to listen to them exit
   // and do your own del every time - they will then not leak and just
   // self-cleanup without needing a del of the obj on run. but other
   // languages don't like this, so if you dont care to listen to end/death
   // and then del/unref the obj there... always del/unref it immediately.
}

static void
_cb_exe_out(void *data, const Efl_Event *event EINA_UNUSED)
{
   Eo *obj = data;
   efl_io_reader_can_read_set(obj, EINA_TRUE);
}

static void
_cb_exe_in(void *data, const Efl_Event *event EINA_UNUSED)
{
   Eo *obj = data;
   efl_io_writer_can_write_set(obj, EINA_TRUE);
}
#endif

//////////////////////////////////////////////////////////////////////////


EOLIAN static void
_efl_exe_env_set(Eo *obj EINA_UNUSED, Efl_Exe_Data *pd, Efl_Core_Env *env)
{
   if (pd->env == env) return;

   if (pd->env)
     efl_unref(pd->env);
   pd->env = env;
   if (pd->env)
     efl_ref(pd->env);
}

EOLIAN static Efl_Core_Env*
_efl_exe_env_get(const Eo *obj EINA_UNUSED, Efl_Exe_Data *pd)
{
   return pd->env;
}

EOLIAN static void
_efl_exe_signal(Eo *obj EINA_UNUSED, Efl_Exe_Data *pd, Efl_Exe_Signal sig)
{
#ifdef _WIN32
   switch (sig)
     {
      case EFL_EXE_SIGNAL_INT:  _process_end(pd, SIGINT);  break;
      case EFL_EXE_SIGNAL_QUIT: _process_end(pd, SIGQUIT); break;
      case EFL_EXE_SIGNAL_TERM: _process_end(pd, SIGTERM); break;
      case EFL_EXE_SIGNAL_KILL: _process_end(pd, SIGKILL); break;
      default: ERR("Windows has no such signal."); break;
     }
#else
   int s = 0;
   if (pd->pid == -1) return;

   switch (sig)
     {
      case EFL_EXE_SIGNAL_INT:  s = SIGINT;  pd->exit_signalled = EINA_TRUE; break;
      case EFL_EXE_SIGNAL_QUIT: s = SIGQUIT; pd->exit_signalled = EINA_TRUE; break;
      case EFL_EXE_SIGNAL_TERM: s = SIGTERM; pd->exit_signalled = EINA_TRUE; break;
      case EFL_EXE_SIGNAL_KILL: s = SIGKILL; pd->exit_signalled = EINA_TRUE; break;
      case EFL_EXE_SIGNAL_CONT: s = SIGCONT; break;
      case EFL_EXE_SIGNAL_STOP: s = SIGSTOP; break;
      case EFL_EXE_SIGNAL_HUP:  s = SIGHUP;  break;
      case EFL_EXE_SIGNAL_USR1: s = SIGUSR1; break;
      case EFL_EXE_SIGNAL_USR2: s = SIGUSR2; break;
      default: return;
     }
   kill(pd->pid, s);
#endif
}

EOLIAN static void
_efl_exe_exe_flags_set(Eo *obj EINA_UNUSED, Efl_Exe_Data *pd, Efl_Exe_Flags flags)
{
   pd->flags = flags;
}

EOLIAN static Efl_Exe_Flags
_efl_exe_exe_flags_get(const Eo *obj EINA_UNUSED, Efl_Exe_Data *pd)
{
   return pd->flags;
}

EOLIAN static void
_efl_exe_efl_task_priority_set(Eo *obj EINA_UNUSED, Efl_Exe_Data *pd, Efl_Task_Priority priority)
{
   efl_task_priority_set(efl_super(obj, MY_CLASS), priority);
#ifdef _WIN32
   if (pd->process && (priority >= EFL_TASK_PRIORITY_NORMAL) &&
       (priority <= EFL_TASK_PRIORITY_ULTRA))
     SetPriorityClass(pd->process, primap[priority]);
#else
   int p = 0;

   if (pd->pid != -1)
     {
        if ((priority >= EFL_TASK_PRIORITY_NORMAL) &&
            (priority <= EFL_TASK_PRIORITY_ULTRA))
          p = primap[priority];
     }
   setpriority(PRIO_PROCESS, pd->pid, p);
#endif
}

EOLIAN static Efl_Task_Priority
_efl_exe_efl_task_priority_get(const Eo *obj EINA_UNUSED, Efl_Exe_Data *pd)
{
   Efl_Task_Priority pri = EFL_TASK_PRIORITY_NORMAL;

#ifdef _WIN32
   DWORD priority_class = pd->process ? GetPriorityClass(pd->process) : 0;
   int i;

   pri = efl_task_priority_get(efl_super(obj, MY_CLASS));
   for (i = EFL_TASK_PRIORITY_NORMAL; i <= EFL_TASK_PRIORITY_ULTRA; i++)
     {
        if (primap[i] == priority_class) pri = i;
     }
#else
   int p, i, dist = 0x7fffffff, d;

   if (pd->pid == -1)
     return efl_task_priority_get(efl_super(obj, MY_CLASS));
   // p is -20 -> 19
   errno = 0;
   p = getpriority(PRIO_PROCESS, pd->pid);
   if (errno != 0)
     return efl_task_priority_get(efl_super(obj, MY_CLASS));

   // find the closest matching priority in primap
   for (i = EFL_TASK_PRIORITY_NORMAL; i <= EFL_TASK_PRIORITY_ULTRA; i++)
     {
        d = primap[i] - p;
        if (d < 0) d = -d;
        if (d < dist)
          {
             pri = i;
             dist = d;
          }
     }

   Efl_Task_Data *td = efl_data_scope_get(obj, EFL_TASK_CLASS);
   if (td) td->priority = pri;
#endif
   return pri;
}

EOLIAN static Eina_Bool
_efl_exe_efl_task_run(Eo *obj, Efl_Exe_Data *pd)
{
#ifdef _WIN32
   Efl_Task_Data *td = efl_data_scope_get(obj, EFL_TASK_CLASS);
   Efl_Exe_Win32_Setup setup = { 0 };

   if (pd->run) return EINA_FALSE;
   setup.command = efl_core_command_line_command_get(obj);
   if (!setup.command) return EINA_FALSE;
   setup.env = pd->env;
   setup.hide_io = !!(pd->flags & EFL_EXE_FLAGS_HIDE_IO);
   setup.exit_with_parent = (td->flags & EFL_TASK_FLAGS_EXIT_WITH_PARENT) ||
     (pd->flags & EFL_EXE_FLAGS_TERM_WITH_PARENT);
   if ((td->priority >= EFL_TASK_PRIORITY_NORMAL) &&
       (td->priority <= EFL_TASK_PRIORITY_ULTRA))
     setup.creation_flags = primap[td->priority];
   if (setup.hide_io) setup.creation_flags |= CREATE_NO_WINDOW;
   if (pd->flags & EFL_EXE_FLAGS_GROUP_LEADER)
     setup.creation_flags |= CREATE_NEW_PROCESS_GROUP;

   if (td->flags & EFL_TASK_FLAGS_USE_STDIN)
     {
        pd->fd.in = _efl_exe_win32_pipe_writer_new(&setup.in);
        if (!pd->fd.in) goto end;
     }
   if (td->flags & EFL_TASK_FLAGS_USE_STDOUT)
     {
        pd->fd.out = _efl_exe_win32_pipe_reader_new(&setup.out);
        if (!pd->fd.out) goto end;
     }
   pd->process = _efl_exe_win32_run(&setup, &pd->pid);
end:
   if (setup.in) CloseHandle(setup.in);
   if (setup.out) CloseHandle(setup.out);
   if (!pd->process)
     {
        _in_close(pd);
        _out_close(pd);
        return EINA_FALSE;
     }

   pd->run = EINA_TRUE;
   _handle_watch(obj, &pd->exit_handler, pd->process, _cb_exe_exit);
   if (pd->fd.out)
     _handle_watch(obj, &pd->fd.out_handler,
                   _efl_exe_win32_pipe_event_get(pd->fd.out), _cb_exe_out);
   return EINA_TRUE;
#else
   Eo *loop;
   Efl_Task_Data *tdl = NULL, *td = efl_data_scope_get(obj, EFL_TASK_CLASS);
   Eina_Iterator *itr = NULL;
   const char *cmd;
   char **newenv = NULL, **env = NULL, **e;
   int devnull;
   int pipe_stdin[2];
   int pipe_stdout[2];
   int pipe_exited[2];
   int ret;

   if (pd->run) return EINA_FALSE;
   if (pd->pid != -1) return EINA_FALSE;
   if (!td) return EINA_FALSE;

   // get a cmdline to run
   cmd = efl_core_command_line_command_get(obj);
   if (!cmd) return EINA_FALSE;

   ret = pipe(pipe_exited);
   if (EINA_UNLIKELY(ret != 0))
     {
        const int error = errno;
        ERR("pipe() failed: %s", strerror(error));
        return EINA_FALSE;
     }

   pd->fd.exited_read = pipe_exited[0];
   pd->fd.exited_write = pipe_exited[1];
   eina_file_close_on_exec(pd->fd.exited_write,  EINA_TRUE);
   eina_file_close_on_exec(pd->fd.exited_read,  EINA_TRUE);

   if (td->flags & EFL_TASK_FLAGS_USE_STDIN)
     {
        ret = pipe(pipe_stdin);
        if (EINA_UNLIKELY(ret != 0))
          {
             const int error = errno;
             ERR("pipe() failed: %s", strerror(error));
             return EINA_FALSE;
          }
        pd->fd.in = pipe_stdin[1];
        if (fcntl(pd->fd.in, F_SETFL, O_NONBLOCK) < 0)
          ERR("can't set pipe to NONBLOCK");
        eina_file_close_on_exec(pd->fd.in, EINA_TRUE);
        pd->fd.in_handler =
          efl_add(EFL_LOOP_HANDLER_CLASS, obj,
                  efl_loop_handler_fd_set(efl_added, pd->fd.in),
                  efl_event_callback_add
                    (efl_added, EFL_LOOP_HANDLER_EVENT_WRITE, _cb_exe_in, obj));
     }
   if (td->flags & EFL_TASK_FLAGS_USE_STDOUT)
     {
        ret = pipe(pipe_stdout);
        if (EINA_UNLIKELY(ret != 0))
          {
             const int error = errno;
             ERR("pipe() failed: %s", strerror(error));
             return EINA_FALSE;
          }
        pd->fd.out = pipe_stdout[0];
        if (fcntl(pd->fd.out, F_SETFL, O_NONBLOCK) < 0)
          ERR("can't set pipe to NONBLOCK");
        eina_file_close_on_exec(pd->fd.out, EINA_TRUE);
        pd->fd.out_handler =
          efl_add(EFL_LOOP_HANDLER_CLASS, obj,
                  efl_loop_handler_fd_set(efl_added, pd->fd.out),
                  efl_event_callback_add
                    (efl_added, EFL_LOOP_HANDLER_EVENT_READ, _cb_exe_out, obj),
                  efl_loop_handler_active_set
                    (efl_added, EFL_LOOP_HANDLER_FLAGS_READ));
     }

   _ecore_signal_pid_lock();
   // get these before the fork to avoid heap malloc deadlocks
   loop = efl_provider_find(obj, EFL_LOOP_CLASS);
   if (loop) tdl = efl_data_scope_get(loop, EFL_TASK_CLASS);
   /* The child's environment is built here, as an array of NAME=VALUE: no heap
    * work or lock is safe between fork and exec in a multithreaded process.
    */
   if (pd->env)
     {
        const char *key;
        int count = 0, i = 0;

        itr = efl_core_env_content_get(pd->env);
        EINA_ITERATOR_FOREACH(itr, key)
          {
             count++;
          }
        eina_iterator_free(itr);
        itr = NULL;

        newenv = malloc(sizeof(char *) * (count + 1));
        if (!newenv)
          {
             _ecore_signal_pid_unlock();
             return EINA_FALSE;
          }

        itr = efl_core_env_content_get(pd->env);
        EINA_ITERATOR_FOREACH(itr, key)
          {
             const char *value = efl_core_env_get(pd->env, key);
             size_t klen = strlen(key);
             size_t vlen = value ? strlen(value) : 0;
             char *entry;

             if (i >= count) break;
             entry = malloc(klen + vlen + 2);
             if (!entry) break;
             memcpy(entry, key, klen);
             entry[klen] = '=';
             if (vlen) memcpy(entry + klen + 1, value, vlen);
             entry[klen + 1 + vlen] = '\0';
             newenv[i] = entry;
             i++;
          }
        eina_iterator_free(itr);
        itr = NULL;
        newenv[i] = NULL;
     }
   sigset_t newset, oldset;

   sigemptyset(&newset);
   sigaddset(&newset, SIGPIPE);
   sigaddset(&newset, SIGALRM);
   sigaddset(&newset, SIGCHLD);
   sigaddset(&newset, SIGUSR1);
   sigaddset(&newset, SIGUSR2);
   sigaddset(&newset, SIGHUP);
   sigaddset(&newset, SIGQUIT);
   sigaddset(&newset, SIGINT);
   sigaddset(&newset, SIGTERM);
   sigaddset(&newset, SIGBUS);
   sigaddset(&newset, SIGCONT);
   sigaddset(&newset, SIGWINCH);
# ifdef SIGEMT
   sigaddset(&newset, SIGEMT);
# endif
# ifdef SIGIO
   sigaddset(&newset, SIGIO);
# endif
# ifdef SIGTSTP
   sigaddset(&newset, SIGTSTP);
# endif
# ifdef SIGTTIN
   sigaddset(&newset, SIGTTIN);
# endif
# ifdef SIGTTOU
   sigaddset(&newset, SIGTTOU);
# endif
# ifdef SIGVTALRM
   sigaddset(&newset, SIGVTALRM);
# endif
# ifdef SIGPWR
   sigaddset(&newset, SIGPWR);
# endif
   // block all those nasty signals we don't want messing with things
   // in signal handlers while we go from fork to exec in the child
   pthread_sigmask(SIG_BLOCK, &newset, &oldset);
   pd->pid = fork();

   if (pd->pid != 0)
     {
        pthread_sigmask(SIG_SETMASK, &oldset, NULL);
        if (itr) eina_iterator_free(itr);
        // the child has its own copy of these now
        if (newenv)
          {
             char **e2;

             for (e2 = newenv; *e2; e2++)
               {
                  free(*e2);
               }
             free(newenv);
             newenv = NULL;
          }
        // parent process is here inside this if block
        if (td->flags & EFL_TASK_FLAGS_USE_STDIN)  close(pipe_stdin[0]);
        if (td->flags & EFL_TASK_FLAGS_USE_STDOUT) close(pipe_stdout[1]);
        // fork failed... close up and clean and release locks
        if (pd->pid == -1)
          {
             _close_fds(pd);
             _ecore_signal_pid_unlock();
             return EINA_FALSE;
          }
        // register this pid in the core sigchild/pid exit code watcher
        _ecore_signal_pid_register(pd->pid, pd->fd.exited_write);
        pd->exit_handler =
          efl_add(EFL_LOOP_HANDLER_CLASS, obj,
                  efl_loop_handler_fd_set(efl_added, pd->fd.exited_read),
                  efl_event_callback_add(efl_added,
                                         EFL_LOOP_HANDLER_EVENT_READ,
                                         _cb_exe_exit_read, obj),
                  efl_loop_handler_active_set(efl_added,
                                              EFL_LOOP_HANDLER_FLAGS_READ));
        _ecore_signal_pid_unlock();
        pd->run = EINA_TRUE;
        return EINA_TRUE;
     }
   struct sigaction sa;
   int sig;

   sa.sa_handler = SIG_DFL;
   sa.sa_flags = 0;
   sigemptyset(&sa.sa_mask);
   for (sig = 0; sig < 32; sig++) sigaction(sig, &sa, NULL);
   // this code is in the child here, and is temporary setup until we
   // exec() the child to replace everything.

   if (td->flags & EFL_TASK_FLAGS_USE_STDIN)  close(pipe_stdin[1]);
   if (td->flags & EFL_TASK_FLAGS_USE_STDOUT) close(pipe_stdout[0]);
   // set priority of self
   if ((td->priority >= EFL_TASK_PRIORITY_NORMAL) &&
       (td->priority <= EFL_TASK_PRIORITY_ULTRA))
     setpriority(PRIO_PROCESS, 0, primap[td->priority]);

   // if we want to hide or use any of the stdio, close the fd's
   if ((td->flags & EFL_TASK_FLAGS_USE_STDIN) ||
       (pd->flags & EFL_EXE_FLAGS_HIDE_IO))
     close(STDIN_FILENO);
   if ((td->flags & EFL_TASK_FLAGS_USE_STDOUT) ||
       (pd->flags & EFL_EXE_FLAGS_HIDE_IO))
     close(STDOUT_FILENO);
   if ((pd->flags & EFL_EXE_FLAGS_HIDE_IO))
     close(STDERR_FILENO);

   if (!(td->flags & EFL_TASK_FLAGS_USE_STDIN) &&
       (pd->flags & EFL_EXE_FLAGS_HIDE_IO))
     {
        // hide stdin
        devnull = open("/dev/null", O_RDONLY);
        if (devnull < 0) _exit(1);
        if (dup2(devnull, STDIN_FILENO) < 0) _exit(1);
        close(devnull);
     }
   else if ((td->flags & EFL_TASK_FLAGS_USE_STDIN))
     {
        // hook up stdin to the pipe going to the parent
        if (dup2(pipe_stdin[0], STDIN_FILENO) < 0) _exit(1);
        close(pipe_stdin[0]);
     }

   if (!(td->flags & EFL_TASK_FLAGS_USE_STDOUT) &&
       (pd->flags & EFL_EXE_FLAGS_HIDE_IO))
     {
        // hide stdout
        devnull = open("/dev/null", O_WRONLY);
        if (devnull < 0) _exit(1);
        if (dup2(devnull, STDOUT_FILENO) < 0) _exit(1);
        close(devnull);
     }
   else if ((td->flags & EFL_TASK_FLAGS_USE_STDOUT))
     {
        // hook up stdout to the pipe going to the parent
        if (dup2(pipe_stdout[1], STDOUT_FILENO) < 0) _exit(1);
        close(pipe_stdout[1]);
     }

   if ((pd->flags & EFL_EXE_FLAGS_HIDE_IO))
     {
        // hide stderr
        devnull = open("/dev/null", O_WRONLY);
        if (devnull < 0) _exit(1);
        if (dup2(devnull, STDERR_FILENO) < 0) _exit(1);
        close(devnull);
     }

   if (!tdl) _exit(1);

   // clear systemd notify socket... only relevant for systemd world,
   // otherwise shouldn't be trouble
# if defined (__FreeBSD__) || defined (__OpenBSD__) || defined(__NetBSD__)
   _dl_environ = dlsym(NULL, "environ");
   if (_dl_environ) env = *_dl_environ;
# else
   env = environ;
# endif
   if (env)
     {
        Eina_Bool shuffle = EINA_FALSE;

        for (e = env; *e; e++)
          {
             if (!shuffle)
               {
                  if (!strncmp(e[0], "NOTIFY_SOCKET=", 14))
                    shuffle = EINA_TRUE;
               }
             if (shuffle) e[0] = e[1];
          }
     }

   // the environment built before the fork replaces the one inherited
   if (newenv)
     {
# if defined (__FreeBSD__) || defined (__OpenBSD__) || defined(__NetBSD__)
        if (_dl_environ) *_dl_environ = newenv;
        else ERR("Can't find envrion symbol");
# else
        environ = newenv;
# endif
     }

   // close all fd's other than the first 3 (0, 1, 2) and exited write fd
   int except[2] = { 0, -1 };
   except[0] = pd->fd.exited_write;
   eina_file_close_from(3, except);
# ifdef HAVE_PRCTL
   if ((pd->flags & EFL_EXE_FLAGS_TERM_WITH_PARENT))
     {
        prctl(PR_SET_PDEATHSIG, SIGTERM);
     }
# elif defined(HAVE_PROCCTL)
   if ((pd->flags & EFL_EXE_FLAGS_TERM_WITH_PARENT))
     {
        int sig = SIGTERM;
        procctl(P_PID, 0, PROC_PDEATHSIG_CTL, &sig);
     }
# endif
   pthread_sigmask(SIG_SETMASK, &oldset, NULL);
   // actually execute!
   _exec(cmd, pd->flags, td->flags);
   // we couldn't exec... uh oh. HAAAAAAAALP!
   if ((errno == EACCES)  || (errno == EINVAL) || (errno == ELOOP) ||
       (errno == ENOEXEC) || (errno == ENOMEM))
     _exit(126);
   _exit(127);
   return EINA_FALSE;
#endif
}

EOLIAN static void
_efl_exe_efl_task_end(Eo *obj EINA_UNUSED, Efl_Exe_Data *pd)
{
#ifdef _WIN32
   _process_end(pd, SIGINT);
#else
   if (pd->pid == -1) return;
   pd->exit_signalled = EINA_TRUE;
   kill(pd->pid, SIGINT);
#endif
}

EOLIAN static int
_efl_exe_exit_signal_get(const Eo *obj EINA_UNUSED, Efl_Exe_Data *pd)
{
   return pd->exit_signal;
}

EOLIAN static int
_efl_exe_pid_get(const Eo *obj EINA_UNUSED, Efl_Exe_Data *pd)
{
#ifdef _WIN32
   return pd->pid;
#else
   if (pd->pid != -1)
     return pd->pid;
#endif
   return 0;
}

EOLIAN static Efl_Object *
_efl_exe_efl_object_constructor(Eo *obj, Efl_Exe_Data *pd)
{
   obj = efl_constructor(efl_super(obj, MY_CLASS));
#ifdef _WIN32
#else
   pd->pid = -1;
   pd->fd.in = -1;
   pd->fd.out = -1;
   pd->fd.exited_read = -1;
   pd->fd.exited_write = -1;
#endif
   pd->fd.can_write = EINA_TRUE;
   pd->flags = 0;
   pd->exit_signal = -1;
   /* both default to true, as Efl.Io.Closer documents */
   pd->close_on_exec = EINA_TRUE;
   pd->close_on_invalidate = EINA_TRUE;
   return obj;
}

EOLIAN static void
_efl_exe_efl_object_destructor(Eo *obj, Efl_Exe_Data *pd)
{
#ifdef _WIN32
   if (pd->run && (!pd->exit_called) && (!pd->exit_signalled))
     ERR("Exe being destroyed while child has not exited yet.");
   _in_close(pd);
   _out_close(pd);
   _process_close(pd);
#else
   if ((!pd->exit_called) && (!pd->exit_signalled))
     ERR("Exe being destroyed while child has not exited yet.");
   /* even after a close(), which keeps the write end: nothing may be written
    * to that descriptor number once it is closed */
   if (pd->fd.exited_write >= 0)
     {
        _ecore_signal_pid_lock();
        _ecore_signal_pid_unregister(pd->pid, pd->fd.exited_write);
        _ecore_signal_pid_unlock();
     }
   if (pd->fd.exited_read >= 0)
     {
        close(pd->fd.exited_read);
        pd->fd.exited_read = -1;
        efl_del(pd->exit_handler);
        pd->exit_handler = NULL;
     }
   if (pd->fd.in_handler) efl_del(pd->fd.in_handler);
   if (pd->fd.out_handler) efl_del(pd->fd.out_handler);
   pd->fd.in_handler = NULL;
   pd->fd.out_handler = NULL;
   if (pd->close_on_invalidate) _close_fds(pd);
#endif
   efl_destructor(efl_super(obj, MY_CLASS));
}

EOLIAN static Eina_Error
_efl_exe_efl_io_closer_close(Eo *obj, Efl_Exe_Data *pd)
{
   EINA_SAFETY_ON_TRUE_RETURN_VAL(efl_io_closer_closed_get(obj), EBADF);
   efl_io_writer_can_write_set(obj, EINA_FALSE);
   efl_io_reader_can_read_set(obj, EINA_FALSE);
   efl_io_reader_eos_set(obj, EINA_TRUE);
#ifdef _WIN32
   _in_close(pd);
   _out_close(pd);
   _handle_unwatch(&pd->exit_handler);
#else
   if (pd->fd.in >= 0) close(pd->fd.in);
   if (pd->fd.out >= 0) close(pd->fd.out);
   if (pd->fd.exited_read >= 0) close(pd->fd.exited_read);
   if (pd->fd.in_handler) efl_del(pd->fd.in_handler);
   if (pd->fd.out_handler) efl_del(pd->fd.out_handler);
   pd->fd.in = -1;
   pd->fd.out = -1;
   pd->fd.exited_read = -1;
   pd->fd.in_handler = NULL;
   pd->fd.out_handler = NULL;
#endif
   return 0;
}

/* Efl.Exe has three descriptors, so it cannot take close_on_exec and
 * close_on_invalidate from Efl.Io.Closer_Fd. Its pipes belong to the child and
 * stay close-on-exec: the setter refuses to turn that off.
 */
EOLIAN static Eina_Bool
_efl_exe_efl_io_closer_close_on_exec_set(Eo *obj EINA_UNUSED, Efl_Exe_Data *pd,
                                         Eina_Bool close_on_exec)
{
   if (close_on_exec) return EINA_TRUE;

   ERR("Efl.Exe keeps its pipes close-on-exec; they belong to the child.");
   pd->close_on_exec = EINA_TRUE;
   return EINA_FALSE;
}

EOLIAN static Eina_Bool
_efl_exe_efl_io_closer_close_on_exec_get(const Eo *obj EINA_UNUSED,
                                         Efl_Exe_Data *pd)
{
   return pd->close_on_exec;
}

EOLIAN static void
_efl_exe_efl_io_closer_close_on_invalidate_set(Eo *obj EINA_UNUSED, Efl_Exe_Data *pd,
                                               Eina_Bool close_on_invalidate)
{
   pd->close_on_invalidate = close_on_invalidate;
}

EOLIAN static Eina_Bool
_efl_exe_efl_io_closer_close_on_invalidate_get(const Eo *obj EINA_UNUSED,
                                               Efl_Exe_Data *pd)
{
   return pd->close_on_invalidate;
}

EOLIAN static Eina_Bool
_efl_exe_efl_io_closer_closed_get(const Eo *obj EINA_UNUSED, Efl_Exe_Data *pd)
{
#ifdef _WIN32
   if ((!pd->fd.in) && (!pd->fd.out)) return EINA_TRUE;
#else
   if ((pd->fd.in == -1) && (pd->fd.out == -1)) return EINA_TRUE;
#endif
   return EINA_FALSE;
}

EOLIAN static Eina_Error
_efl_exe_efl_io_reader_read(Eo *obj, Efl_Exe_Data *pd, Eina_Rw_Slice *rw_slice)
{
#ifdef _WIN32
   ssize_t r = -1;

   if (pd->fd.out) r = _efl_exe_win32_pipe_read(pd->fd.out, rw_slice->mem, rw_slice->len);
   if (r > 0)
     {
        rw_slice->len = r;
        return 0;
     }

   rw_slice->len = 0;
   if (r < 0) rw_slice->mem = NULL;
   efl_io_reader_can_read_set(obj, EINA_FALSE);
   if (r < 0) return EINVAL;
   efl_io_reader_eos_set(obj, EINA_TRUE);
   _out_close(pd);
   _exe_exit_eval(obj, pd);
   return EPIPE;
#else
   ssize_t r;

   errno = 0;
   if (pd->fd.out == -1) goto err;

   do
     {
        errno = 0;
        r = read(pd->fd.out, rw_slice->mem, rw_slice->len);
        if (r == -1)
          {
             if (errno == EINTR) continue;
             goto err;
          }
     }
   while (r == -1);

   rw_slice->len = r;
   if (r == 0)
     {
        efl_io_reader_can_read_set(obj, EINA_FALSE);
        efl_io_reader_eos_set(obj, EINA_TRUE);
        close(pd->fd.out);
        pd->fd.out = -1;
        efl_del(pd->fd.out_handler);
        pd->fd.out_handler = NULL;
        _exe_exit_eval(obj, pd);
        return EPIPE;
     }
   return 0;
err:
   if ((pd->fd.out != -1) && (errno != EAGAIN))
     {
        close(pd->fd.out);
        pd->fd.out = -1;
        efl_del(pd->fd.out_handler);
        pd->fd.out_handler = NULL;
     }
   rw_slice->len = 0;
   rw_slice->mem = NULL;
   efl_io_reader_can_read_set(obj, EINA_FALSE);
   _exe_exit_eval(obj, pd);
   return EINVAL;
#endif
}

EOLIAN static void
_efl_exe_efl_io_reader_can_read_set(Eo *obj, Efl_Exe_Data *pd, Eina_Bool can_read)
{
   Eina_Bool old = efl_io_reader_can_read_get(obj);
   if (old == can_read) return;
   pd->fd.can_read = can_read;
#ifdef _WIN32
   if (!pd->fd.out) return;
   if (!can_read)
     _handle_watch(obj, &pd->fd.out_handler,
                   _efl_exe_win32_pipe_event_get(pd->fd.out), _cb_exe_out);
#else
   if (!pd->fd.out_handler) return;
   if (can_read)
     efl_loop_handler_active_set(pd->fd.out_handler, 0);
   else
     efl_loop_handler_active_set(pd->fd.out_handler,
                                 EFL_LOOP_HANDLER_FLAGS_READ);
#endif
   efl_event_callback_call(obj, EFL_IO_READER_EVENT_CAN_READ_CHANGED, &can_read);
}

EOLIAN static Eina_Bool
_efl_exe_efl_io_reader_can_read_get(const Eo *obj EINA_UNUSED, Efl_Exe_Data *pd)
{
   return pd->fd.can_read;
}

EOLIAN static void
_efl_exe_efl_io_reader_eos_set(Eo *obj, Efl_Exe_Data *pd, Eina_Bool is_eos)
{
   Eina_Bool old = efl_io_reader_eos_get(obj);
   if (old == is_eos) return;

   pd->fd.eos_read = is_eos;
   if (!is_eos) return;
#ifdef _WIN32
   _handle_unwatch(&pd->fd.out_handler);
#else
   if (pd->fd.out_handler)
     efl_loop_handler_active_set(pd->fd.out_handler, 0);
#endif
   efl_event_callback_call(obj, EFL_IO_READER_EVENT_EOS, NULL);
}

EOLIAN static Eina_Bool
_efl_exe_efl_io_reader_eos_get(const Eo *obj EINA_UNUSED, Efl_Exe_Data *pd)
{
   return pd->fd.eos_read;
}

EOLIAN static Eina_Error
_efl_exe_efl_io_writer_write(Eo *obj, Efl_Exe_Data *pd, Eina_Slice *slice, Eina_Slice *remaining)
{
#ifdef _WIN32
   ssize_t r = -1;

   if (!slice) return EINVAL;
   errno = EBADF;
   if (pd->fd.in) r = _efl_exe_win32_pipe_write(pd->fd.in, slice->mem, slice->len);
   if (r >= 0)
     {
        if (remaining)
          {
             remaining->len = slice->len - r;
             remaining->bytes = slice->bytes + r;
          }
        slice->len = r;
        if (r > 0) efl_io_writer_can_write_set(obj, EINA_FALSE);
        return 0;
     }

   if (errno != EAGAIN) _in_close(pd);
   if (remaining) *remaining = *slice;
   slice->len = 0;
   slice->mem = NULL;
   efl_io_writer_can_write_set(obj, EINA_FALSE);
   return EINVAL;
#else
   ssize_t r;

   errno = 0;
   if (pd->fd.in == -1) goto err;
   if (!slice) return EINVAL;

   do
     {
        errno = 0;
        r = write(pd->fd.in, slice->mem, slice->len);
        if (r == -1)
          {
             if (errno == EINTR) continue;
             goto err;
          }
     }
   while (r == -1);

   if (remaining)
     {
        remaining->len = slice->len - r;
        remaining->bytes = slice->bytes + r;
     }
   slice->len = r;

   if (slice->len > 0)
     efl_io_writer_can_write_set(obj, EINA_FALSE);
   if (r == 0)
     {
        close(pd->fd.in);
        pd->fd.in = -1;
        efl_del(pd->fd.in_handler);
        pd->fd.in_handler = NULL;
        _exe_exit_eval(obj, pd);
        return EPIPE;
     }
   return 0;
err:
   if ((pd->fd.in != -1) && (errno != EAGAIN))
     {
        close(pd->fd.in);
        pd->fd.in = -1;
        efl_del(pd->fd.in_handler);
        pd->fd.in_handler = NULL;
     }
   if (remaining) *remaining = *slice;
   slice->len = 0;
   slice->mem = NULL;
   efl_io_writer_can_write_set(obj, EINA_FALSE);
   _exe_exit_eval(obj, pd);
   return EINVAL;
#endif
}

EOLIAN static void
_efl_exe_efl_io_writer_can_write_set(Eo *obj, Efl_Exe_Data *pd, Eina_Bool can_write)
{
   Eina_Bool old = efl_io_writer_can_write_get(obj);
   if (old == can_write) return;
   pd->fd.can_write = can_write;
#ifdef _WIN32
   if (pd->fd.in && (!can_write))
     _handle_watch(obj, &pd->fd.in_handler,
                   _efl_exe_win32_pipe_event_get(pd->fd.in), _cb_exe_in);
#else
   if (can_write)
     efl_loop_handler_active_set(pd->fd.in_handler, 0);
   else
     efl_loop_handler_active_set(pd->fd.in_handler,
                                 EFL_LOOP_HANDLER_FLAGS_WRITE);
#endif
   efl_event_callback_call(obj, EFL_IO_WRITER_EVENT_CAN_WRITE_CHANGED, &can_write);
}

EOLIAN static Eina_Bool
_efl_exe_efl_io_writer_can_write_get(const Eo *obj EINA_UNUSED, Efl_Exe_Data *pd)
{
   return pd->fd.can_write;
}

//////////////////////////////////////////////////////////////////////////

#include "efl_exe.eo.c"
