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

#include "eio_private.h"
#include "Eio.h"

#ifdef HAVE_SYS_INOTIFY_H
# include <sys/inotify.h>
#endif

/*============================================================================*
 *                                  Local                                     *
 *============================================================================*/

/**
 * @cond LOCAL
 */

typedef struct _Eio_Inotify_Table Eio_Inotify_Table;

struct _Eio_Inotify_Table
{
   int mask;
   int *ev_file_code;
   int *ev_dir_code;
};

/* One inode has one watch descriptor, however many monitors watch it: the
 * hash maps a descriptor to the first backend of the watch, and shared_next
 * links the others. */
struct _Eio_Monitor_Backend
{
   Eio_Monitor *parent;
   Eio_Monitor_Backend *shared_next;

   int hwnd;

   Eina_Bool keep_watch : 1;
};

static Ecore_Fd_Handler *_inotify_fdh = NULL;
static Eina_Hash *_inotify_monitors = NULL;
static Eina_Bool reseting;

#define EIO_INOTIFY_LINE(Ino, Ef, Ed)		\
  { Ino, &EIO_MONITOR_##Ef, &EIO_MONITOR_##Ed }

static const Eio_Inotify_Table match[] = {
  EIO_INOTIFY_LINE(IN_ATTRIB, FILE_MODIFIED, DIRECTORY_MODIFIED),
  EIO_INOTIFY_LINE(IN_CLOSE_WRITE, FILE_CLOSED, DIRECTORY_CLOSED),
  EIO_INOTIFY_LINE(IN_MODIFY, FILE_MODIFIED, DIRECTORY_MODIFIED),
  EIO_INOTIFY_LINE(IN_MOVED_FROM, FILE_DELETED, DIRECTORY_DELETED),
  EIO_INOTIFY_LINE(IN_MOVED_TO, FILE_CREATED, DIRECTORY_CREATED),
  EIO_INOTIFY_LINE(IN_DELETE, FILE_DELETED, DIRECTORY_DELETED),
  EIO_INOTIFY_LINE(IN_CREATE, FILE_CREATED, DIRECTORY_CREATED),
  EIO_INOTIFY_LINE(IN_DELETE_SELF, SELF_DELETED, SELF_DELETED),
  EIO_INOTIFY_LINE(IN_MOVE_SELF, SELF_DELETED, SELF_DELETED),
  EIO_INOTIFY_LINE(IN_UNMOUNT, SELF_DELETED, SELF_DELETED)
};

/* Frees a whole watch: the backend and the ones that share it. Not its
 * kernel watch when keep_watch is set, as another backend inherits it. */
static void
_eio_inotify_del(void *data)
{
   Eio_Monitor_Backend *emb = data;
   Eio_Monitor_Backend *next;
   int fd;

   /* the watches a fork reset drops were made on an instance that is closed
    * by then, and the number of its descriptor may be the new one's */
   if ((emb->hwnd) && (!emb->keep_watch) && (!reseting))
     {
        fd = ecore_main_fd_handler_fd_get(_inotify_fdh);
        inotify_rm_watch(fd, emb->hwnd);
     }

   while (emb)
     {
        next = emb->shared_next;
        free(emb);
        emb = next;
     }
}

static void
_eio_inotify_events(Eio_Monitor_Backend *backend, const char *file, int mask)
{
   char *tmp;
   unsigned int length;
   unsigned int tmp_length;
   unsigned int i;
   Eina_Bool is_dir;

   if (backend->parent->delete_me)
     return;

   length = file ? strlen(file) : 0;
   tmp_length = eina_stringshare_strlen(backend->parent->path) + length + 2;
   tmp = alloca(sizeof (char) * tmp_length);

   if (length > 0)
     snprintf(tmp, tmp_length, "%s/%s", backend->parent->path, file);
   else
     snprintf(tmp, tmp_length, "%s", backend->parent->path);


   is_dir = !!(mask & IN_ISDIR);

   for (i = 0; i < sizeof (match) / sizeof (Eio_Inotify_Table); ++i)
     if (match[i].mask & mask)
       {
          _eio_monitor_send(backend->parent, tmp, is_dir ? *match[i].ev_dir_code : *match[i].ev_file_code);
       }

   /* special case for IN_IGNORED */
   if (mask & IN_IGNORED)
     {
        _eio_monitor_rename(backend->parent, tmp);
     }
}

static Eina_Bool
_eio_inotify_handler(void *data EINA_UNUSED, Ecore_Fd_Handler *fdh)
{
   Eio_Monitor_Backend *backend;
   unsigned char buffer[16384];
   struct inotify_event *event;
   int i = 0, fd;
   int event_size;
   ssize_t size;

   fd = ecore_main_fd_handler_fd_get(fdh);
   if (fd < 0) return ECORE_CALLBACK_RENEW;

   size = read(fd, buffer, sizeof(buffer));
   while ((i + (int) sizeof(struct inotify_event)) <= (int) size)
     {
        event = (struct inotify_event *)&buffer[i];
        event_size = sizeof(struct inotify_event) + event->len;
        if ((event_size + i) > size) break ;
        i += event_size;

        // No need to waste time looking up for just destroyed handler
        if ((event->mask & IN_IGNORED)) continue ;

        /* every monitor of the watch hears the event: they only queue it,
         * so none of them goes away meanwhile */
        for (backend = eina_hash_find(_inotify_monitors, &event->wd);
             backend; backend = backend->shared_next)
          {
             if (!backend->parent) continue ;

             _eio_inotify_events(backend, (event->len ? event->name : NULL), event->mask);
          }
     }

   return ECORE_CALLBACK_RENEW;
}

/**
 * @endcond
 */
static Eina_Bool fork_reset_registered;
static void
_eio_monitor_reset(void *data EINA_UNUSED)
{
   Eina_Hash *h = _inotify_monitors;
   Eina_Iterator *it;
   Eio_Monitor_Backend *head;
   Eio_Monitor_Backend *backend;

   _inotify_monitors = NULL;
   reseting = 1;
   eio_monitor_backend_shutdown();
   eio_monitor_backend_init();
   if (h)
     {
        it = eina_hash_iterator_data_new(h);
        EINA_ITERATOR_FOREACH(it, head)
          {
             for (backend = head; backend; backend = backend->shared_next)
               {
                  eio_monitor_backend_add(backend->parent);
               }
          }
        eina_iterator_free(it);
     }
   eina_hash_free(h);
   reseting = 0;
}
/*============================================================================*
 *                                 Global                                     *
 *============================================================================*/

/**
 * @cond LOCAL
 */

/**
 * @endcond
 */

void eio_monitor_backend_init(void)
{
   int fd;

   /* Registered whether or not inotify answers, so that shutdown can always
    * take it back: a fork reset callback left behind outlives eina's lists,
    * and the next ecore_init appends to freed memory. inotify does run out,
    * at 128 instances per user by default. */
   if ((!reseting) && (!fork_reset_registered))
     fork_reset_registered = ecore_fork_reset_callback_add(_eio_monitor_reset, NULL);

   fd = inotify_init();
   if (fd < 0)
     return;

   eina_file_close_on_exec(fd, EINA_TRUE);

   _inotify_fdh = ecore_main_fd_handler_add(fd, ECORE_FD_READ, _eio_inotify_handler, NULL, NULL, NULL);
   if (!_inotify_fdh)
     {
        close(fd);
        return;
     }

   _inotify_monitors = eina_hash_int32_new(_eio_inotify_del);
}

void eio_monitor_backend_shutdown(void)
{
   Eina_Iterator *it;
   Eio_Monitor_Backend *head;
   Eio_Monitor_Backend *backend;
   int fd;

   if ((!reseting) && (fork_reset_registered))
     {
        ecore_fork_reset_callback_del(_eio_monitor_reset, NULL);
        fork_reset_registered = EINA_FALSE;
     }

   if (!_inotify_fdh) return;

   /* The monitors still referenced outlive the backends this frees. */
   if (_inotify_monitors)
     {
        it = eina_hash_iterator_data_new(_inotify_monitors);
        EINA_ITERATOR_FOREACH(it, head)
          {
             for (backend = head; backend; backend = backend->shared_next)
               {
                  if (backend->parent) backend->parent->backend = NULL;
               }
          }
        eina_iterator_free(it);
     }

   eina_hash_free(_inotify_monitors);
   _inotify_monitors = NULL;

   fd = ecore_main_fd_handler_fd_get(_inotify_fdh);
   ecore_main_fd_handler_del(_inotify_fdh);
   _inotify_fdh = NULL;

   if (fd < 0)
     return;

   close(fd);
}

void eio_monitor_backend_add(Eio_Monitor *monitor)
{
   Eio_Monitor_Backend *backend;
   Eio_Monitor_Backend *head;
   int mask =
     IN_ATTRIB |
     IN_CLOSE_WRITE |
     IN_MOVED_FROM |
     IN_MOVED_TO |
     IN_DELETE |
     IN_CREATE |
     IN_MODIFY |
     IN_DELETE_SELF |
     IN_MOVE_SELF |
     IN_UNMOUNT;

   if (!_inotify_fdh)
     {
        eio_monitor_fallback_add(monitor);
        return;
     }

   backend = calloc(1, sizeof (Eio_Monitor_Backend));
   if (!backend)
     {
        eio_monitor_fallback_add(monitor);
        return;
     }

   backend->parent = monitor;
   backend->hwnd = inotify_add_watch(ecore_main_fd_handler_fd_get(_inotify_fdh), monitor->path, mask);
   if (backend->hwnd < 0)
     {
        if (errno != EACCES)
          eio_monitor_fallback_add(monitor);

        free(backend);
        return;
     }

   monitor->backend = backend;

   head = eina_hash_find(_inotify_monitors, &backend->hwnd);
   if (head)
     {
        backend->shared_next = head->shared_next;
        head->shared_next = backend;
        return;
     }

   eina_hash_direct_add(_inotify_monitors, &backend->hwnd, backend);
}

void eio_monitor_backend_del(Eio_Monitor *monitor)
{
   Eio_Monitor_Backend *backend;
   Eio_Monitor_Backend *head;
   Eio_Monitor_Backend *previous;
   Eio_Monitor_Backend *next;

   backend = monitor->backend;
   monitor->backend = NULL;
   if (!backend) return;

   backend->parent = NULL;

   /* The kernel watch goes with its last backend. */
   head = eina_hash_find(_inotify_monitors, &backend->hwnd);
   if ((head) && (head != backend))
     {
        previous = head;
        while (previous->shared_next != backend)
          {
             previous = previous->shared_next;
          }
        previous->shared_next = backend->shared_next;
        free(backend);
     }
   else if ((head) && (head->shared_next))
     {
        next = head->shared_next;
        head->shared_next = NULL;
        head->keep_watch = EINA_TRUE;
        eina_hash_del(_inotify_monitors, &head->hwnd, head);
        eina_hash_direct_add(_inotify_monitors, &next->hwnd, next);
     }
   else
     eina_hash_del(_inotify_monitors, &backend->hwnd, backend);
}

Eina_Bool eio_monitor_context_check(const Eio_Monitor *monitor EINA_UNUSED, const char *path EINA_UNUSED)
{
   return EINA_TRUE;
}


/*============================================================================*
 *                                   API                                      *
 *============================================================================*/
