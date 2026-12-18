#ifndef _ELPUT_ASYNC_OPEN_H
# define _ELPUT_ASYNC_OPEN_H

# include <Eina.h>
# include <Ecore.h>

/* A device open that libinput asks for from the input init thread, carried
 * to the main loop that does it. The main loop owns it from the feedback
 * message on and must give it to _elput_async_open_reply() exactly once. */
typedef struct _Elput_Async_Open
{
   struct _Elput_Manager *manager;
   char *path;
   int flags;
   int reply_fd;
} Elput_Async_Open;

/* Called on the thread: hands an Elput_Async_Open to the main loop with
 * ecore_thread_feedback() and waits for its reply. Returns the fd, or -1 when
 * the open failed, the thread got cancelled or no reply came within timeout
 * seconds. */
int _elput_async_open_request(Ecore_Thread *thread, struct _Elput_Manager *manager, const char *path, int flags, double timeout);

/* Called on the main loop: gives fd to the request and frees ao. Returns
 * EINA_FALSE when the request gave up already: the caller still owns fd. */
Eina_Bool _elput_async_open_reply(Elput_Async_Open *ao, int fd);

#endif
