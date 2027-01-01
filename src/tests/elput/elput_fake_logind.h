#ifndef _ELPUT_FAKE_LOGIND_H
# define _ELPUT_FAKE_LOGIND_H

# include <Eina.h>

/* logind, as far as elput can tell: a process that owns its name on the bus of
 * a test, and lends the devices of a single session */

/* Stands for the card: logind names it as a DRM device in its signals */
# define FAKE_LOGIND_CARD "/dev/zero"
# define FAKE_LOGIND_SESSION_PATH "/org/freedesktop/login1/session/test"

typedef struct
{
   int takes; /* devices lent */
   int refusals; /* calls answered with an error */
   int held; /* devices lent now */
   int controlled; /* whether someone is in control of the session */
} Fake_Logind;

/* What logind did so far, NULL when there is no dbus-daemon to run it on */
const volatile Fake_Logind *fake_logind_start(void);
void fake_logind_stop(void);

#endif
