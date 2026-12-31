/* EIO - EFL data type library
 * Copyright (C) 2011 Enlightenment Developers:
 *           Cedric Bail <cedric.bail@free.fr>
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library;
 * if not, see <http://www.gnu.org/licenses/>.
 */

#include <evil_private.h> /* evil_wchar_to_char evil_last_error_get */

#include "eio_private.h"
#include "Eio.h"

/*============================================================================*
 *                                  Local                                     *
 *============================================================================*/

/**
 * @cond LOCAL
 */

typedef struct _Eio_Monitor_Win32_Watcher Eio_Monitor_Win32_Watcher;

/* What a watcher tells its monitor of: a removed entry is gone by the time
 * it is reported, so only the filter of the watcher says what it was. */
typedef enum
{
   EIO_MONITOR_WIN32_WATCH_FILES, /* files, and the changes of any entry */
   EIO_MONITOR_WIN32_WATCH_DIRECTORIES,
   EIO_MONITOR_WIN32_WATCH_SELF /* the monitored directory, in its parent */
} Eio_Monitor_Win32_Watch;

/* The system drops all the changes made between two reads when they do not
 * fit, and 64 KB is the most it takes for a directory on the network:
 * https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-readdirectorychangesw */
#define EIO_MONITOR_WIN32_FILES_BUFFER_SIZE 65536
#define EIO_MONITOR_WIN32_DIRECTORIES_BUFFER_SIZE 4096

struct _Eio_Monitor_Win32_Watcher
{
   OVERLAPPED               overlapped;
   Eio_Monitor_Backend     *backend;
   Ecore_Win32_Handler     *h;
   HANDLE                   handle;
   HANDLE                   event;
   DWORD                   *buffer;
   DWORD                    buffer_size;
   Eio_Monitor_Win32_Watch  watch;
   Eina_Bool                reading : 1;
};

struct _Eio_Monitor_Backend
{
   EINA_INLIST;

   Eio_Monitor               *parent;
   Eio_Monitor_Win32_Watcher *watcher_file;
   Eio_Monitor_Win32_Watcher *watcher_dir;
   Eio_Monitor_Win32_Watcher *watcher_parent;
   Eina_Stringshare          *name; /* of the monitored path in its parent */
   Eina_Bool                  is_file : 1;
   Eina_Bool                  self_deleted : 1;
};

static Eina_Inlist *_win32_backends = NULL;

static void
_eio_monitor_win32_self_deleted(Eio_Monitor_Backend *backend)
{
   if (backend->self_deleted) return;
   backend->self_deleted = EINA_TRUE;
   _eio_monitor_send(backend->parent, backend->parent->path, EIO_MONITOR_SELF_DELETED);
}

static void
_eio_monitor_win32_file_event(Eio_Monitor_Backend *backend, DWORD action)
{
   Eio_Monitor *monitor = backend->parent;

   switch (action)
     {
      case FILE_ACTION_ADDED:
      case FILE_ACTION_RENAMED_NEW_NAME:
        backend->self_deleted = EINA_FALSE;
        _eio_monitor_send(monitor, monitor->path, EIO_MONITOR_FILE_CREATED);
        break;

      case FILE_ACTION_REMOVED:
      case FILE_ACTION_RENAMED_OLD_NAME:
        _eio_monitor_send(monitor, monitor->path, EIO_MONITOR_FILE_DELETED);
        _eio_monitor_win32_self_deleted(backend);
        break;

      case FILE_ACTION_MODIFIED:
        _eio_monitor_send(monitor, monitor->path, EIO_MONITOR_FILE_MODIFIED);
        break;
     }
}

static void
_eio_monitor_win32_directory_event(Eio_Monitor_Backend *backend, const char *name,
                                   DWORD action, Eina_Bool is_dir)
{
   Eina_Stringshare *path;
   DWORD attributes;

   path = eina_stringshare_printf("%s/%s", backend->parent->path, name);

   switch (action)
     {
      case FILE_ACTION_ADDED:
      case FILE_ACTION_RENAMED_NEW_NAME:
        _eio_monitor_send(backend->parent, path,
                          is_dir ? EIO_MONITOR_DIRECTORY_CREATED : EIO_MONITOR_FILE_CREATED);
        break;

      case FILE_ACTION_REMOVED:
      case FILE_ACTION_RENAMED_OLD_NAME:
        _eio_monitor_send(backend->parent, path,
                          is_dir ? EIO_MONITOR_DIRECTORY_DELETED : EIO_MONITOR_FILE_DELETED);
        break;

      case FILE_ACTION_MODIFIED:
        attributes = GetFileAttributes(path);
        /* gone since: what tells of it is on its way */
        if (attributes == INVALID_FILE_ATTRIBUTES) break;
        _eio_monitor_send(backend->parent, path,
                          (attributes & FILE_ATTRIBUTE_DIRECTORY) ?
                          EIO_MONITOR_DIRECTORY_MODIFIED : EIO_MONITOR_FILE_MODIFIED);
        break;
     }

   eina_stringshare_del(path);
}

static void
_eio_monitor_win32_event(Eio_Monitor_Win32_Watcher *w, const FILE_NOTIFY_INFORMATION *fni)
{
   Eio_Monitor_Backend *backend = w->backend;
   wchar_t *wname;
   char *name;

   wname = malloc(fni->FileNameLength + sizeof(wchar_t));
   if (!wname) return;
   memcpy(wname, fni->FileName, fni->FileNameLength);
   wname[fni->FileNameLength / sizeof(wchar_t)] = 0;
   name = evil_wchar_to_char(wname);
   free(wname);
   if (!name) return;

   if (w->watch == EIO_MONITOR_WIN32_WATCH_SELF)
     {
        if (((fni->Action == FILE_ACTION_REMOVED) ||
             (fni->Action == FILE_ACTION_RENAMED_OLD_NAME)) &&
            (!strcasecmp(name, backend->name)))
          _eio_monitor_win32_self_deleted(backend);
     }
   else if (backend->is_file)
     {
        if (!strcasecmp(name, backend->name))
          _eio_monitor_win32_file_event(backend, fni->Action);
     }
   else
     _eio_monitor_win32_directory_event(backend, name, fni->Action,
                                        w->watch == EIO_MONITOR_WIN32_WATCH_DIRECTORIES);

   free(name);
}

static Eina_Bool
_eio_monitor_win32_read(Eio_Monitor_Win32_Watcher *w)
{
   DWORD filter;

   if (w->watch == EIO_MONITOR_WIN32_WATCH_FILES)
     filter =
       FILE_NOTIFY_CHANGE_FILE_NAME |
       FILE_NOTIFY_CHANGE_ATTRIBUTES |
       FILE_NOTIFY_CHANGE_SIZE |
       FILE_NOTIFY_CHANGE_LAST_WRITE |
       FILE_NOTIFY_CHANGE_LAST_ACCESS |
       FILE_NOTIFY_CHANGE_CREATION |
       FILE_NOTIFY_CHANGE_SECURITY;
   else
     filter = FILE_NOTIFY_CHANGE_DIR_NAME;

   w->reading = !!ReadDirectoryChangesW(w->handle, w->buffer, w->buffer_size, FALSE,
                                        filter, NULL, &w->overlapped, NULL);
   return w->reading;
}

/* Until its last handle is closed, a deleted directory keeps its name. */
static void
_eio_monitor_win32_watcher_close(Eio_Monitor_Win32_Watcher *w)
{
   DWORD length;

   if (w->reading)
     {
        /* the system writes in the watcher until the read is over */
        CancelIoEx(w->handle, &w->overlapped);
        GetOverlappedResult(w->handle, &w->overlapped, &length, TRUE);
        w->reading = EINA_FALSE;
     }
   if (w->event) CloseHandle(w->event);
   if (w->handle != INVALID_HANDLE_VALUE) CloseHandle(w->handle);
   w->event = NULL;
   w->handle = INVALID_HANDLE_VALUE;
}

/* Tells of the changes of the read that is over and starts the next one.
 * Returns ERROR_SUCCESS, or why there is no next one. */
static DWORD
_eio_monitor_win32_read_end(Eio_Monitor_Win32_Watcher *w)
{
   const FILE_NOTIFY_INFORMATION *fni;
   DWORD length;
   DWORD error;

   w->reading = EINA_FALSE;
   if (!GetOverlappedResult(w->handle, &w->overlapped, &length, FALSE))
     {
        error = GetLastError();
        if (error != ERROR_NOTIFY_ENUM_DIR) return error;
        length = 0;
     }

   if (length == 0)
     WRN("Too many changes at once for the monitor of '%s': some are lost.",
         w->backend->parent->path);
   else
     {
        fni = (const FILE_NOTIFY_INFORMATION *)w->buffer;
        _eio_monitor_win32_event(w, fni);
        while (fni->NextEntryOffset)
          {
             fni = (const FILE_NOTIFY_INFORMATION *)((const char *)fni + fni->NextEntryOffset);
             _eio_monitor_win32_event(w, fni);
          }
     }

   return _eio_monitor_win32_read(w) ? ERROR_SUCCESS : GetLastError();
}

static Eina_Bool
_eio_monitor_win32_cb(void *data, Ecore_Win32_Handler *wh EINA_UNUSED)
{
   Eio_Monitor_Win32_Watcher *w = data;
   DWORD error;

   if (!HasOverlappedIoCompleted(&w->overlapped)) return ECORE_CALLBACK_RENEW;

   /* The first change of a burst ends the read on its own, and the system
    * keeps the others for the next one: they belong to the same iteration
    * of the main loop. */
   error = _eio_monitor_win32_read_end(w);
   if ((error == ERROR_SUCCESS) && (HasOverlappedIoCompleted(&w->overlapped)))
     error = _eio_monitor_win32_read_end(w);
   if (error == ERROR_SUCCESS) return ECORE_CALLBACK_RENEW;

   /* the error a directory being deleted gives to those who watch it */
   if (error != ERROR_ACCESS_DENIED)
     ERR("Monitor of '%s' stopped: %s", w->backend->parent->path, evil_format_message(error));
   else if ((w->watch != EIO_MONITOR_WIN32_WATCH_SELF) && (!w->backend->is_file))
     _eio_monitor_win32_self_deleted(w->backend);
   _eio_monitor_win32_watcher_close(w);
   w->h = NULL;
   return ECORE_CALLBACK_CANCEL;
}

static void
_eio_monitor_win32_watcher_free(Eio_Monitor_Win32_Watcher *w)
{
   if (!w) return;

   if (w->h) ecore_main_win32_handler_del(w->h);
   _eio_monitor_win32_watcher_close(w);
   free(w->buffer);
   free(w);
}

static Eio_Monitor_Win32_Watcher *
_eio_monitor_win32_watcher_new(Eio_Monitor_Backend *backend, const char *directory,
                               Eio_Monitor_Win32_Watch watch)
{
   Eio_Monitor_Win32_Watcher *w;

   w = calloc(1, sizeof(Eio_Monitor_Win32_Watcher));
   if (!w) return NULL;

   w->backend = backend;
   w->watch = watch;
   w->buffer_size = (watch == EIO_MONITOR_WIN32_WATCH_FILES) ?
     EIO_MONITOR_WIN32_FILES_BUFFER_SIZE : EIO_MONITOR_WIN32_DIRECTORIES_BUFFER_SIZE;

   w->handle = CreateFile(directory,
                          FILE_LIST_DIRECTORY,
                          FILE_SHARE_READ |
                          FILE_SHARE_WRITE |
                          FILE_SHARE_DELETE,
                          NULL,
                          OPEN_EXISTING,
                          FILE_FLAG_BACKUP_SEMANTICS |
                          FILE_FLAG_OVERLAPPED,
                          NULL);
   if (w->handle == INVALID_HANDLE_VALUE) goto on_error;

   w->buffer = malloc(w->buffer_size);
   if (!w->buffer) goto on_error;

   w->event = CreateEvent(NULL, TRUE, FALSE, NULL);
   if (!w->event) goto on_error;
   w->overlapped.hEvent = w->event;

   if (!_eio_monitor_win32_read(w))
     {
        ERR("%s", evil_last_error_get());
        goto on_error;
     }

   w->h = ecore_main_win32_handler_add(w->event, _eio_monitor_win32_cb, w);
   if (!w->h) goto on_error;

   return w;

on_error:
   _eio_monitor_win32_watcher_free(w);
   return NULL;
}

static void
_eio_monitor_win32_backend_free(Eio_Monitor_Backend *backend)
{
   _eio_monitor_win32_watcher_free(backend->watcher_parent);
   _eio_monitor_win32_watcher_free(backend->watcher_dir);
   _eio_monitor_win32_watcher_free(backend->watcher_file);
   eina_stringshare_del(backend->name);
   free(backend);
}

/**
 * @endcond
 */

/*============================================================================*
 *                                 Global                                     *
 *============================================================================*/

/**
 * @cond LOCAL
 */

void eio_monitor_backend_init(void)
{
}

void eio_monitor_backend_shutdown(void)
{
   Eio_Monitor_Backend *backend;

   /* The monitors still referenced outlive the main loop of the watchers. */
   EINA_INLIST_FREE(_win32_backends, backend)
     {
        _win32_backends = eina_inlist_remove(_win32_backends, EINA_INLIST_GET(backend));
        backend->parent->backend = NULL;
        _eio_monitor_win32_backend_free(backend);
     }
}

void eio_monitor_backend_add(Eio_Monitor *monitor)
{
   char path[PATH_MAX];
   char parent[PATH_MAX];
   Eio_Monitor_Backend *backend;
   const char *name;
   DWORD attributes;
   size_t length;

   if (!_fullpath(path, monitor->path, PATH_MAX))
     goto fallback;

   attributes = GetFileAttributes(path);
   if (attributes == INVALID_FILE_ATTRIBUTES)
     goto fallback;

   /* the root of a drive, as "C:\", is the one that needs its last separator */
   length = strlen(path);
   if ((length > 3) && (path[length - 1] == '\\'))
     path[length - 1] = '\0';

   name = strrchr(path, '\\') + 1;
   memcpy(parent, path, name - path);
   parent[name - path] = '\0';

   backend = calloc(1, sizeof (Eio_Monitor_Backend));
   if (!backend)
     goto fallback;

   backend->parent = monitor;
   backend->name = eina_stringshare_add(name);
   backend->is_file = !(attributes & FILE_ATTRIBUTE_DIRECTORY);

   backend->watcher_file = _eio_monitor_win32_watcher_new(backend,
                                                          backend->is_file ? parent : path,
                                                          EIO_MONITOR_WIN32_WATCH_FILES);
   if (!backend->watcher_file)
     goto free_backend;

   if (!backend->is_file)
     {
        backend->watcher_dir = _eio_monitor_win32_watcher_new(backend, path,
                                                              EIO_MONITOR_WIN32_WATCH_DIRECTORIES);
        if (!backend->watcher_dir)
          goto free_backend;
     }

   if ((!backend->is_file) && (name[0]))
     {
        backend->watcher_parent = _eio_monitor_win32_watcher_new(backend, parent,
                                                                 EIO_MONITOR_WIN32_WATCH_SELF);
        if (!backend->watcher_parent)
          goto free_backend;
     }

   _win32_backends = eina_inlist_append(_win32_backends, EINA_INLIST_GET(backend));
   monitor->fallback = EINA_FALSE;
   monitor->backend = backend;

   return;

 free_backend:
   _eio_monitor_win32_backend_free(backend);
 fallback:
   INF("falling back to poll monitoring");
   eio_monitor_fallback_add(monitor);
}

void eio_monitor_backend_del(Eio_Monitor *monitor)
{
   Eio_Monitor_Backend *backend;

   if (monitor->fallback)
     {
        eio_monitor_fallback_del(monitor);
        return;
     }

   backend = monitor->backend;
   monitor->backend = NULL;
   if (!backend) return;

   _win32_backends = eina_inlist_remove(_win32_backends, EINA_INLIST_GET(backend));
   _eio_monitor_win32_backend_free(backend);
}

Eina_Bool eio_monitor_context_check(const Eio_Monitor *monitor, const char *path)
{
   return EINA_TRUE;
}


/**
 * @endcond
 */


/*============================================================================*
 *                                   API                                      *
 *============================================================================*/
