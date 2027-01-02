/* Internal header are to be used only inside efl itself. */
#ifndef _ELDBUS_INTERNAL_H
#define _ELDBUS_INTERNAL_H

#ifdef EAPI
# undef EAPI
#endif

#ifdef _WIN32
# ifdef EFL_BUILD
#  ifdef DLL_EXPORT
#   define EAPI __declspec(dllexport)
#  else
#   define EAPI
#  endif
# else
#  define EAPI __declspec(dllimport)
# endif
#else
# ifdef __GNUC__
#  if __GNUC__ >= 4
#   define EAPI __attribute__ ((visibility("default")))
#  else
#   define EAPI
#  endif
# else
#  define EAPI
# endif
#endif

/* A child of a fork inherits the connections of its parent, and they are still
 * the parent's: unreffing one, or deleting its signal handlers, proxies or
 * service objects, writes on the socket of the parent (a RemoveMatch takes the
 * match rule of the parent with it), and the reply timeouts of the pending
 * calls of the parent run in the child.
 *
 * While set, a fork reset (ecore_fork_reset() in the child) makes the child
 * forget those connections: their sockets are closed without a byte sent on
 * them and their handlers and timers are removed, before any other reset
 * callback runs. The connections stay valid objects that their holders can
 * unref; no callback of theirs runs until then, and their pending calls end
 * with the Canceled error, as on any unref. A connection the child asks for
 * afterwards is a new one. Set it before fork() and clear it in both processes
 * once the child has reset. */
EAPI void eldbus_fork_forget_set(Eina_Bool forget);

#undef EAPI
#define EAPI

#endif
