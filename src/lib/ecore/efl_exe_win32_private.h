#ifndef EFL_EXE_WIN32_PRIVATE_H
#define EFL_EXE_WIN32_PRIVATE_H

#ifndef WIN32_LEAN_AND_MEAN
# define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#undef WIN32_LEAN_AND_MEAN

/* The parent's end of a pipe to a child. Reads and writes do not block: one
 * of them may be pending, and the event is signaled once it is over. */
typedef struct _Efl_Exe_Win32_Pipe Efl_Exe_Win32_Pipe;

typedef struct
{
   const char *command; /* shell-style, as Efl.Core.Command_Line has it */
   Efl_Core_Env *env; /* NULL to inherit the one of this process */
   HANDLE in, out; /* the child's ends, NULL without a pipe */
   DWORD creation_flags;
   Eina_Bool hide_io : 1;
   Eina_Bool exit_with_parent : 1;
} Efl_Exe_Win32_Setup;

/* The child's end is inheritable, and is to be closed once the child runs. */
Efl_Exe_Win32_Pipe *_efl_exe_win32_pipe_reader_new(HANDLE *child_end);
Efl_Exe_Win32_Pipe *_efl_exe_win32_pipe_writer_new(HANDLE *child_end);

/* What was written still reaches the child. */
void _efl_exe_win32_pipe_free(Efl_Exe_Win32_Pipe *p);

HANDLE _efl_exe_win32_pipe_event_get(const Efl_Exe_Win32_Pipe *p);

/* As read() and write() on a pipe that does not block: -1 with EAGAIN in
 * errno while an operation is pending, 0 at the end of what there is to read,
 * EPIPE when nobody reads anymore. */
ssize_t _efl_exe_win32_pipe_read(Efl_Exe_Win32_Pipe *p, void *mem, size_t len);
ssize_t _efl_exe_win32_pipe_write(Efl_Exe_Win32_Pipe *p, const void *mem, size_t len);

/* Gives the process, which the caller closes, or NULL. */
HANDLE _efl_exe_win32_run(const Efl_Exe_Win32_Setup *setup, int *pid);

/* Asks the windows of the process to close. EINA_FALSE if it has none. */
Eina_Bool _efl_exe_win32_windows_close(int pid);

#endif
