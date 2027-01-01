#ifndef EFL_THREAD_PRIVATE_H
#define EFL_THREAD_PRIVATE_H

#include <errno.h>
#include <unistd.h>

#ifdef _WIN32
# include <winsock2.h>
# include <evil_private.h> /* pipe fcntl */

/* pipe() gives sockets on Windows: read(), write() and close() do not take
 * them, and their errors are not in errno. */
static inline ssize_t
_pipe_result(int ret)
{
   if (ret != SOCKET_ERROR) return ret;

   switch (WSAGetLastError())
     {
      case WSAEWOULDBLOCK:
        errno = EAGAIN;
        break;
      case WSAECONNABORTED:
      case WSAECONNRESET:
      case WSAESHUTDOWN:
        errno = EPIPE;
        break;
      case WSAENOTSOCK:
        errno = EBADF;
        break;
      default:
        errno = EINVAL;
        break;
     }
   return -1;
}

# define _pipe_read(fd, buffer, size)  _pipe_result(recv((fd), (char *)(buffer), size, 0))
# define _pipe_write(fd, buffer, size) _pipe_result(send((fd), (const char *)(buffer), size, 0))
# define _pipe_close(fd)               closesocket(fd)
#else
# define _pipe_read(fd, buffer, size)  read((fd), buffer, size)
# define _pipe_write(fd, buffer, size) write((fd), buffer, size)
# define _pipe_close(fd)               close(fd)
#endif

#endif
