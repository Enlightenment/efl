#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <errno.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>

#include "elput_async_open.h"

#define ELPUT_ASYNC_OPEN_POLL_MS 100

static Eina_Bool
_elput_async_open_fd_read(int sock, int *fd)
{
   ssize_t r;

   do
     {
        r = recv(sock, fd, sizeof(int), MSG_DONTWAIT);
     }
   while ((r < 0) && (errno == EINTR));
   return (r == sizeof(int));
}

int
_elput_async_open_request(Ecore_Thread *thread, struct _Elput_Manager *manager, const char *path, int flags, double timeout)
{
   Elput_Async_Open *ao;
   struct pollfd pfd;
   double deadline;
   int sv[2];
   int fd = -1;

   ao = calloc(1, sizeof(Elput_Async_Open));
   if (!ao) return -1;
   ao->path = strdup(path);
   if (!ao->path) goto err;
   if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sv) < 0) goto err;

   ao->manager = manager;
   ao->flags = flags;
   ao->reply_fd = sv[1];
   if (!ecore_thread_feedback(thread, ao))
     {
        close(sv[0]);
        close(sv[1]);
        goto err;
     }

   pfd.fd = sv[0];
   pfd.events = POLLIN;
   deadline = ecore_time_get() + timeout;
   while (!ecore_thread_check(thread))
     {
        pfd.revents = 0;
        if (poll(&pfd, 1, ELPUT_ASYNC_OPEN_POLL_MS) > 0) break;
        if (ecore_time_get() >= deadline) break;
     }

   /* Past this, a reply fails to send and its fd stays with the main loop.
    * One sent before is still queued, and read here. */
   shutdown(sv[0], SHUT_RD);
   if (!_elput_async_open_fd_read(sv[0], &fd)) fd = -1;
   close(sv[0]);
   return fd;

err:
   free(ao->path);
   free(ao);
   return -1;
}

Eina_Bool
_elput_async_open_reply(Elput_Async_Open *ao, int fd)
{
   ssize_t r;

   do
     {
        r = send(ao->reply_fd, &fd, sizeof(int), MSG_NOSIGNAL);
     }
   while ((r < 0) && (errno == EINTR));
   close(ao->reply_fd);
   free(ao->path);
   free(ao);
   return (r == sizeof(int));
}
