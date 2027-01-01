#ifndef ECORE_TEST_PIPE_H
#define ECORE_TEST_PIPE_H

/* On Windows pipe() gives two sockets, which read(), write() and close() do
 * not take. */
#ifdef _WIN32
# include <winsock2.h>
# include <evil_private.h> /* pipe */
# define pipe_write(fd, buffer, size) send((fd), (const char *)(buffer), size, 0)
# define pipe_read(fd, buffer, size)  recv((fd), (char *)(buffer), size, 0)
# define pipe_close(fd)               closesocket(fd)
#else
# include <unistd.h>
# define pipe_write(fd, buffer, size) write((fd), buffer, size)
# define pipe_read(fd, buffer, size)  read((fd), buffer, size)
# define pipe_close(fd)               close(fd)
#endif

#endif
