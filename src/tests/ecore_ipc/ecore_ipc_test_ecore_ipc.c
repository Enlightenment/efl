#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <stdio.h>
#include <unistd.h>

#include <Ecore.h>
#include <Ecore_Con.h>
#include <Ecore_Ipc.h>

#include "ecore_ipc_suite.h"

#define MESSAGE_COUNT 20

typedef struct
{
   int major, minor, ref, ref_to, response;
   unsigned char data[300];
   int size;
} Message;

typedef struct
{
   Message message[MESSAGE_COUNT];
   Ecore_Ipc_Server *server;
   int received_by_server;
   int received_by_client;
} Roundtrip;

/* Deltas of every width, values that only a 4 byte member holds, and a first
 * message with all six members large: its head is the longest there is. */
static void
_messages_fill(Roundtrip *rt)
{
   int i, j;

   for (i = 0; i < MESSAGE_COUNT; i++)
     {
        Message *m = &rt->message[i];

        m->major = i % 5;
        m->minor = (i * 37) % 1000;
        m->ref = i;
        m->ref_to = (i % 2) ? i - 1 : 0;
        m->response = i % 3;
        m->size = (i * 13) % 300;
        for (j = 0; j < m->size; j++)
          m->data[j] = (unsigned char)(i + j);
     }
   rt->message[0].major = 0x12345678;
   rt->message[0].minor = 0x23456789;
   rt->message[0].ref = 0x3456789a;
   rt->message[0].ref_to = 0x456789ab;
   rt->message[0].response = 0x56789abc;
   rt->message[0].size = 200;
   rt->message[1].major = -1;
   rt->message[1].minor = -70000;
   rt->message[1].ref = 0x7fffffff;
   rt->message[2].ref = 0x7ffffff0;
   rt->message[2].response = -2;
}

static void
_message_check(const Message *m, int major, int minor, int ref, int ref_to,
               int response, const void *data, int size)
{
   ck_assert_int_eq(major, m->major);
   ck_assert_int_eq(minor, m->minor);
   ck_assert_int_eq(ref, m->ref);
   ck_assert_int_eq(ref_to, m->ref_to);
   ck_assert_int_eq(response, m->response);
   ck_assert_int_eq(size, m->size);
   if (size > 0) ck_assert(!memcmp(data, m->data, size));
}

static void
_all_sent_check(Roundtrip *rt)
{
   if ((rt->received_by_server == MESSAGE_COUNT) &&
       (rt->received_by_client == MESSAGE_COUNT))
     ecore_main_loop_quit();
}

static Eina_Bool
_client_data(void *data, int type EINA_UNUSED, void *event)
{
   Roundtrip *rt = data;
   Ecore_Ipc_Event_Client_Data *ev = event;

   _message_check(&rt->message[rt->received_by_server], ev->major, ev->minor,
                  ev->ref, ev->ref_to, ev->response, ev->data, ev->size);
   rt->received_by_server++;
   ecore_ipc_client_send(ev->client, ev->major, ev->minor, ev->ref, ev->ref_to,
                         ev->response, ev->data, ev->size);
   _all_sent_check(rt);
   return ECORE_CALLBACK_DONE;
}

static Eina_Bool
_server_data(void *data, int type EINA_UNUSED, void *event)
{
   Roundtrip *rt = data;
   Ecore_Ipc_Event_Server_Data *ev = event;

   _message_check(&rt->message[rt->received_by_client], ev->major, ev->minor,
                  ev->ref, ev->ref_to, ev->response, ev->data, ev->size);
   rt->received_by_client++;
   _all_sent_check(rt);
   return ECORE_CALLBACK_DONE;
}

static Eina_Bool
_server_add(void *data, int type EINA_UNUSED, void *event EINA_UNUSED)
{
   Roundtrip *rt = data;
   int i;

   for (i = 0; i < MESSAGE_COUNT; i++)
     {
        Message *m = &rt->message[i];

        ck_assert_int_gt(ecore_ipc_server_send(rt->server, m->major, m->minor,
                                               m->ref, m->ref_to, m->response,
                                               m->data, m->size), 0);
     }
   return ECORE_CALLBACK_DONE;
}

EFL_START_TEST(ecore_ipc_test_roundtrip)
{
   Roundtrip *rt = calloc(1, sizeof(Roundtrip));
   Ecore_Ipc_Server *listener;
   Ecore_Event_Handler *handlers[3];
   char name[64];

   ck_assert(!!rt);
   _messages_fill(rt);
   /* concurrent runs of the suite each use their own socket */
   snprintf(name, sizeof(name), "ecore-ipc-test-%d", (int)getpid());
   listener = ecore_ipc_server_add(ECORE_IPC_LOCAL_USER, name, 0, NULL);
   ck_assert(!!listener);
   rt->server = ecore_ipc_server_connect(ECORE_IPC_LOCAL_USER, name, 0, NULL);
   ck_assert(!!rt->server);
   handlers[0] = ecore_event_handler_add(ECORE_IPC_EVENT_SERVER_ADD, _server_add, rt);
   handlers[1] = ecore_event_handler_add(ECORE_IPC_EVENT_CLIENT_DATA, _client_data, rt);
   handlers[2] = ecore_event_handler_add(ECORE_IPC_EVENT_SERVER_DATA, _server_data, rt);

   ecore_main_loop_begin();

   ck_assert_int_eq(rt->received_by_server, MESSAGE_COUNT);
   ck_assert_int_eq(rt->received_by_client, MESSAGE_COUNT);
   ecore_event_handler_del(handlers[0]);
   ecore_event_handler_del(handlers[1]);
   ecore_event_handler_del(handlers[2]);
   ecore_ipc_server_del(rt->server);
   ecore_ipc_server_del(listener);
   free(rt);
}
EFL_END_TEST

void
ecore_ipc_test_ecore_ipc(TCase *tc)
{
   tcase_add_test(tc, ecore_ipc_test_roundtrip);
}
