#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <evil_private.h> /* evil_utf8_to_utf16 evil_last_error_get */

#include <Ecore.h>

#include "ecore_private.h"
#include "ecore_exe_private.h"
#include "efl_exe_win32_private.h"

#define PIPE_SIZE (64 * 1024)
#define TRANSFER_SIZE (16 * 1024)

struct _Efl_Exe_Win32_Pipe
{
   HANDLE handle;
   OVERLAPPED overlapped;
   DWORD size; /* of what was read */
   DWORD used; /* what the reader already took of it */
   Eina_Bool reader : 1;
   Eina_Bool pending : 1;
   Eina_Bool ended : 1;
   char data[TRANSFER_SIZE];
};

//////////////////////////////////////////////////////////////////////////

static void
_pipe_read_start(Efl_Exe_Win32_Pipe *p)
{
   p->size = 0;
   p->used = 0;
   if (!ReadFile(p->handle, p->data, sizeof(p->data), NULL, &p->overlapped) &&
       (GetLastError() != ERROR_IO_PENDING))
     {
        p->ended = EINA_TRUE;
        /* an operation that did not start leaves the event as it was */
        SetEvent(p->overlapped.hEvent);
        return;
     }
   p->pending = EINA_TRUE;
}

/* EINA_FALSE while the operation is not over. */
static Eina_Bool
_pipe_operation_finish(Efl_Exe_Win32_Pipe *p)
{
   DWORD size = 0;

   if (!p->pending) return EINA_TRUE;
   if (!GetOverlappedResult(p->handle, &p->overlapped, &size, FALSE))
     {
        if (GetLastError() == ERROR_IO_INCOMPLETE) return EINA_FALSE;
        p->ended = EINA_TRUE;
     }
   p->pending = EINA_FALSE;
   if (p->reader) p->size = size;
   return EINA_TRUE;
}

/* An anonymous pipe cannot be read without blocking, a named one can. */
static Efl_Exe_Win32_Pipe *
_pipe_new(Eina_Bool reader, HANDLE *child_end)
{
   static LONG count = 0;
   SECURITY_ATTRIBUTES inherit = { sizeof(SECURITY_ATTRIBUTES), NULL, TRUE };
   Efl_Exe_Win32_Pipe *p;
   wchar_t name[64];

   p = calloc(1, sizeof(Efl_Exe_Win32_Pipe));
   if (!p) return NULL;
   p->reader = reader;
   p->overlapped.hEvent = CreateEvent(NULL, TRUE, FALSE, NULL);
   if (!p->overlapped.hEvent) goto free_pipe;

   _snwprintf(name, EINA_C_ARRAY_LENGTH(name), L"\\\\.\\pipe\\efl_exe.%lu.%ld",
              GetCurrentProcessId(), InterlockedIncrement(&count));
   p->handle = CreateNamedPipeW(name,
                                (reader ? PIPE_ACCESS_INBOUND : PIPE_ACCESS_OUTBOUND) |
                                FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
                                PIPE_TYPE_BYTE | PIPE_REJECT_REMOTE_CLIENTS,
                                1, PIPE_SIZE, PIPE_SIZE, 0, NULL);
   if (p->handle == INVALID_HANDLE_VALUE) goto close_event;

   *child_end = CreateFileW(name, reader ? GENERIC_WRITE : GENERIC_READ, 0,
                            &inherit, OPEN_EXISTING, 0, NULL);
   if (*child_end == INVALID_HANDLE_VALUE) goto close_handle;

   if (reader) _pipe_read_start(p);
   return p;

close_handle:
   ERR("Cannot open the child's end of a pipe: %s", evil_last_error_get());
   *child_end = NULL;
   CloseHandle(p->handle);
   CloseHandle(p->overlapped.hEvent);
   free(p);
   return NULL;
close_event:
   ERR("Cannot create a pipe: %s", evil_last_error_get());
   CloseHandle(p->overlapped.hEvent);
free_pipe:
   free(p);
   return NULL;
}

Efl_Exe_Win32_Pipe *
_efl_exe_win32_pipe_reader_new(HANDLE *child_end)
{
   return _pipe_new(EINA_TRUE, child_end);
}

Efl_Exe_Win32_Pipe *
_efl_exe_win32_pipe_writer_new(HANDLE *child_end)
{
   return _pipe_new(EINA_FALSE, child_end);
}

static void
_pipe_close(Efl_Exe_Win32_Pipe *p)
{
   CloseHandle(p->handle);
   CloseHandle(p->overlapped.hEvent);
   free(p);
}

static void CALLBACK
_pipe_last_write_done(PTP_CALLBACK_INSTANCE instance EINA_UNUSED, void *data,
                      PTP_WAIT wait, TP_WAIT_RESULT result EINA_UNUSED)
{
   _pipe_close(data);
   CloseThreadpoolWait(wait);
}

void
_efl_exe_win32_pipe_free(Efl_Exe_Win32_Pipe *p)
{
   DWORD size;

   if (!p) return;
   if (!_pipe_operation_finish(p))
     {
        if (!p->reader)
          {
             /* The child has yet to make room for it: closing the pipe now
              * would lose it. It ends with the child at the latest. */
             PTP_WAIT wait = CreateThreadpoolWait(_pipe_last_write_done, p, NULL);

             if (wait)
               {
                  SetThreadpoolWait(wait, p->overlapped.hEvent, NULL);
                  return;
               }
          }
        /* the system writes to the memory of p until it is over */
        CancelIoEx(p->handle, &p->overlapped);
        GetOverlappedResult(p->handle, &p->overlapped, &size, TRUE);
     }
   _pipe_close(p);
}

HANDLE
_efl_exe_win32_pipe_event_get(const Efl_Exe_Win32_Pipe *p)
{
   return p->overlapped.hEvent;
}

ssize_t
_efl_exe_win32_pipe_read(Efl_Exe_Win32_Pipe *p, void *mem, size_t len)
{
   DWORD size;

   if (len == 0)
     {
        errno = EINVAL;
        return -1;
     }
   for (;;)
     {
        if (!_pipe_operation_finish(p))
          {
             errno = EAGAIN;
             return -1;
          }
        if (p->used < p->size) break;
        if (p->ended) return 0;
        /* the child can write nothing, which is not the end */
        _pipe_read_start(p);
     }

   size = p->size - p->used;
   if (size > len) size = len;
   memcpy(mem, p->data + p->used, size);
   p->used += size;
   if (p->used == p->size) _pipe_read_start(p);
   return size;
}

ssize_t
_efl_exe_win32_pipe_write(Efl_Exe_Win32_Pipe *p, const void *mem, size_t len)
{
   if (!_pipe_operation_finish(p))
     {
        errno = EAGAIN;
        return -1;
     }
   if (p->ended)
     {
        errno = EPIPE;
        return -1;
     }
   /* the child would take a write of nothing for the end of its input */
   if (len == 0) return 0;
   if (len > sizeof(p->data)) len = sizeof(p->data);
   memcpy(p->data, mem, len);
   if (!WriteFile(p->handle, p->data, len, NULL, &p->overlapped) &&
       (GetLastError() != ERROR_IO_PENDING))
     {
        p->ended = EINA_TRUE;
        errno = EPIPE;
        return -1;
     }
   p->pending = EINA_TRUE;
   return len;
}

//////////////////////////////////////////////////////////////////////////

/* Quotes an argument the way the C runtime of the child splits them again.
 * https://learn.microsoft.com/en-us/cpp/c-language/parsing-c-command-line-arguments */
static void
_argument_append(Eina_Strbuf *line, const char *arg, const char *to_quote)
{
   const char *s;
   size_t backslashes = 0;

   if (eina_strbuf_length_get(line) > 0) eina_strbuf_append_char(line, ' ');
   if ((*arg) && (!strpbrk(arg, to_quote)))
     {
        eina_strbuf_append(line, arg);
        return;
     }

   eina_strbuf_append_char(line, '"');
   for (s = arg; *s; s++)
     {
        if (*s == '\\') backslashes++;
        else
          {
             /* they only are special in front of a quote */
             if (*s == '"')
               {
                  for (backslashes++; backslashes > 0; backslashes--)
                    eina_strbuf_append_char(line, '\\');
               }
             backslashes = 0;
          }
        eina_strbuf_append_char(line, *s);
     }
   for (; backslashes > 0; backslashes--)
     eina_strbuf_append_char(line, '\\');
   eina_strbuf_append_char(line, '"');
}

/* Takes the next argument of a shell-style command, EINA_FALSE after the last.
 * A backslash only escapes quotes, blanks and itself, so that the usual paths
 * do not need to be escaped. */
static Eina_Bool
_argument_next(const char **command, Eina_Strbuf *arg)
{
   const char *s = *command;
   char quote = 0;

   eina_strbuf_reset(arg);
   while ((*s) && strchr(" \t\r\n", *s)) s++;
   if (!*s) return EINA_FALSE;

   for (; *s; s++)
     {
        if ((*s == '\\') && (quote != '\'') && (s[1]) &&
            strchr(quote ? "\\\"'" : "\\\"' \t", s[1]))
          {
             s++;
             eina_strbuf_append_char(arg, *s);
          }
        else if (quote)
          {
             if (*s == quote) quote = 0;
             else eina_strbuf_append_char(arg, *s);
          }
        else if ((*s == '"') || (*s == '\'')) quote = *s;
        else if (strchr(" \t\r\n", *s)) break;
        else eina_strbuf_append_char(arg, *s);
     }
   *command = s;
   return EINA_TRUE;
}

/* CreateProcess() gives batch files to cmd.exe, which splits the command line
 * by its own rules: an argument could make it run something else.
 * https://flatt.tech/research/posts/batbadbut-you-cant-securely-execute-commands-on-windows/ */
static Eina_Bool
_program_is_batch(const char *program)
{
   size_t len = strlen(program);

   while ((len > 0) && ((program[len - 1] == ' ') || (program[len - 1] == '.')))
     len--;
   return (len >= 4) && (!strncasecmp(program + len - 4, ".bat", 4) ||
                         !strncasecmp(program + len - 4, ".cmd", 4));
}

static wchar_t *
_command_line_new(const char *command)
{
   Eina_Strbuf *line = eina_strbuf_new();
   Eina_Strbuf *arg = eina_strbuf_new();
   Eina_Bool batch = EINA_FALSE;
   wchar_t *ret = NULL;

   while (_argument_next(&command, arg))
     {
        const char *s = eina_strbuf_string_get(arg);

        if (eina_strbuf_length_get(line) == 0) batch = _program_is_batch(s);
        else if (batch && strpbrk(s, "\"%"))
          {
             ERR("A batch file cannot safely get the argument '%s'.", s);
             goto end;
          }
        _argument_append(line, s, batch ? " \t\"&|<>^()" : " \t\"");
     }
   if (eina_strbuf_length_get(line) > 0)
     ret = evil_utf8_to_utf16(eina_strbuf_string_get(line));
end:
   eina_strbuf_free(arg);
   eina_strbuf_free(line);
   return ret;
}

static int
_environment_compare(const void *a, const void *b)
{
   return _wcsicmp(*(wchar_t *const *)a, *(wchar_t *const *)b);
}

/* NAME=VALUE strings one after the other, sorted, with an empty one to end. */
static wchar_t *
_environment_new(Efl_Core_Env *env)
{
   Eina_Strbuf *entry = eina_strbuf_new();
   Eina_Inarray *entries = eina_inarray_new(sizeof(wchar_t *), 64);
   Eina_Iterator *it = efl_core_env_content_get(env);
   const char *key;
   wchar_t **e, *block, *d;
   size_t size = 2;

   EINA_ITERATOR_FOREACH(it, key)
     {
        const char *value = efl_core_env_get(env, key);
        wchar_t *wide;

        eina_strbuf_reset(entry);
        eina_strbuf_append_printf(entry, "%s=%s", key, value ? value : "");
        wide = evil_utf8_to_utf16(eina_strbuf_string_get(entry));
        if (!wide) continue;
        size += wcslen(wide) + 1;
        eina_inarray_push(entries, &wide);
     }
   eina_iterator_free(it);
   eina_strbuf_free(entry);
   eina_inarray_sort(entries, _environment_compare);

   block = d = calloc(size, sizeof(wchar_t));
   EINA_INARRAY_FOREACH(entries, e)
     {
        if (d)
          {
             size_t len = wcslen(*e) + 1;

             memcpy(d, *e, len * sizeof(wchar_t));
             d += len;
          }
        free(*e);
     }
   eina_inarray_free(entries);
   return block;
}

/* What the child gets for one of its standard handles: an inheritable handle
 * of its own, or NULL if this process has nothing to give. */
static HANDLE
_stdio_child_handle_get(HANDLE pipe_end, DWORD std, Eina_Bool hide)
{
   SECURITY_ATTRIBUTES inherit = { sizeof(SECURITY_ATTRIBUTES), NULL, TRUE };
   HANDLE self = GetCurrentProcess();
   HANDLE src = pipe_end;
   HANDLE ret = NULL;

   if ((!src) && hide)
     {
        ret = CreateFileW(L"NUL", (std == STD_INPUT_HANDLE) ? GENERIC_READ : GENERIC_WRITE,
                          FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit,
                          OPEN_EXISTING, 0, NULL);
        return (ret == INVALID_HANDLE_VALUE) ? NULL : ret;
     }
   if (!src) src = GetStdHandle(std);
   if ((!src) || (src == INVALID_HANDLE_VALUE)) return NULL;
   if (!DuplicateHandle(self, src, self, &ret, 0, TRUE, DUPLICATE_SAME_ACCESS))
     return NULL;
   return ret;
}

HANDLE
_efl_exe_win32_run(const Efl_Exe_Win32_Setup *setup, int *pid)
{
   STARTUPINFOEXW si;
   PROCESS_INFORMATION pi;
   HANDLE stdio[3], inherited[3];
   wchar_t *command, *env = NULL;
   SIZE_T size = 0;
   DWORD inherited_nbr = 0;
   BOOL created = FALSE;
   int i;

   command = _command_line_new(setup->command);
   if (!command) return NULL;
   if (setup->env)
     {
        env = _environment_new(setup->env);
        if (!env)
          {
             free(command);
             return NULL;
          }
     }

   stdio[0] = _stdio_child_handle_get(setup->in, STD_INPUT_HANDLE, setup->hide_io);
   stdio[1] = _stdio_child_handle_get(setup->out, STD_OUTPUT_HANDLE, setup->hide_io);
   stdio[2] = _stdio_child_handle_get(NULL, STD_ERROR_HANDLE, setup->hide_io);
   for (i = 0; i < 3; i++)
     {
        if (stdio[i]) inherited[inherited_nbr++] = stdio[i];
     }

   memset(&si, 0, sizeof(si));
   si.StartupInfo.cb = sizeof(si);
   si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
   si.StartupInfo.hStdInput = stdio[0];
   si.StartupInfo.hStdOutput = stdio[1];
   si.StartupInfo.hStdError = stdio[2];

   /* Nothing but these: a child that keeps the pipe of another one open would
    * hide its end. */
   InitializeProcThreadAttributeList(NULL, 1, 0, &size);
   si.lpAttributeList = malloc(size);
   if ((!si.lpAttributeList) ||
       (!InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &size)))
     goto free_attributes;
   if ((inherited_nbr > 0) &&
       (!UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                   inherited, inherited_nbr * sizeof(HANDLE), NULL, NULL)))
     goto delete_attributes;

   /* suspended: it must not start anything before it is in the job */
   created = CreateProcessW(NULL, command, NULL, NULL, inherited_nbr > 0,
                            setup->creation_flags | CREATE_SUSPENDED |
                            CREATE_UNICODE_ENVIRONMENT | EXTENDED_STARTUPINFO_PRESENT,
                            env, NULL, &si.StartupInfo, &pi);
   if (!created)
     WRN("Cannot run '%s': %s", setup->command, evil_last_error_get());

delete_attributes:
   DeleteProcThreadAttributeList(si.lpAttributeList);
free_attributes:
   free(si.lpAttributeList);
   for (i = 0; i < 3; i++)
     {
        if (stdio[i]) CloseHandle(stdio[i]);
     }
   free(env);
   free(command);
   if (!created) return NULL;

   if (setup->exit_with_parent && _ecore_exe_win32_job &&
       (!AssignProcessToJobObject(_ecore_exe_win32_job, pi.hProcess)))
     WRN("'%s' will not exit with its parent: %s", setup->command, evil_last_error_get());
   ResumeThread(pi.hThread);
   CloseHandle(pi.hThread);
   *pid = pi.dwProcessId;
   return pi.hProcess;
}

typedef struct
{
   DWORD pid;
   Eina_Bool found;
} Windows_Close;

static BOOL CALLBACK
_window_close(HWND window, LPARAM data)
{
   Windows_Close *wc = (Windows_Close *)data;
   DWORD pid = 0;

   GetWindowThreadProcessId(window, &pid);
   if ((pid != wc->pid) || (!IsWindowVisible(window))) return TRUE;
   if (PostMessage(window, WM_CLOSE, 0, 0)) wc->found = EINA_TRUE;
   return TRUE;
}

Eina_Bool
_efl_exe_win32_windows_close(int pid)
{
   Windows_Close wc = { pid, EINA_FALSE };

   EnumWindows(_window_close, (LPARAM)&wc);
   return wc.found;
}
