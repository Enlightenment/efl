#ifndef _ELDBUS_FAKE_SERVER_H
#define _ELDBUS_FAKE_SERVER_H

#include <Eldbus.h>

#define FAKE_SERVER_BUS "org.Eldbus.Test"
#define FAKE_SERVER_PATH "/org/eldbus"
#define FAKE_SERVER_INTERFACE "org.Eldbus.FakeServer"
#define FAKE_SERVER_READONLY_PROPERTY "r"
#define FAKE_SERVER_WRITEONLY_PROPERTY "w"
#define FAKE_SERVER_READWRITE_PROPERTY "rw"
#define FAKE_SERVER_SUM_METHOD_NAME "Sum"
#define FAKE_SERVER_PING_METHOD_NAME "Ping"
/* Answers with a D-Bus error every time, so a caller can be shown failing
 * without depending on what a real peer happens to do. */
#define FAKE_SERVER_FAIL_METHOD_NAME "Fail"
#define FAKE_SERVER_FAIL_ERROR_NAME "org.Eldbus.FakeServer.Error.Deliberate"
/* Sums two integers like Sum, but declares every argument under a name the
 * models reserve or cannot use: "self.a" and "x.y" in, "total.sum" out. */
#define FAKE_SERVER_RESERVED_METHOD_NAME "Reserved"
/* Sums two integers like Sum, but two of its arguments declare the same name
 * and the last one declares the positional spelling of another: "a" and "a" in,
 * "arg1" out. */
#define FAKE_SERVER_SHADOWED_METHOD_NAME "Shadowed"
#define FAKE_SERVER_PONG_SIGNAL_NAME "Pong"
/* Takes two integers and answers with two: the quotient, then the remainder. */
#define FAKE_SERVER_DIV_MOD_METHOD_NAME "DivMod"
/* Like Ping, but what it makes the server emit is the Pair signal, which
 * carries two integers: the one it was given and the next one. */
#define FAKE_SERVER_PING_PAIR_METHOD_NAME "PingPair"
#define FAKE_SERVER_PAIR_SIGNAL_NAME "Pair"

typedef struct _Fake_Server_Data Fake_Server_Data;

struct _Fake_Server_Data
{
   int readonly_property;
   int writeonly_property;
   int readwrite_property;
   int pong_response;
   int pair_first;
};

Eldbus_Service_Interface *fake_server_start(Fake_Server_Data *data, const char *name);
void fake_server_stop(Eldbus_Service_Interface *interface);

#endif
