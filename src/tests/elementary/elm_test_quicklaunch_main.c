#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <Elementary.h>
#include <Eldbus.h>

typedef struct
{
   Eina_Bool ran : 1;
   Eina_Bool ended : 1;
} Job_State;

static void
_job_run(void *data, Ecore_Thread *thread EINA_UNUSED)
{
   Job_State *state = data;

   state->ran = EINA_TRUE;
}

static void
_job_end(void *data, Ecore_Thread *thread EINA_UNUSED)
{
   Job_State *state = data;

   state->ended = EINA_TRUE;
   ecore_main_loop_quit();
}

static Eina_Bool
_timeout_cb(void *data EINA_UNUSED)
{
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

static Eina_Bool
_child_works(void)
{
   Job_State state = { EINA_FALSE, EINA_FALSE };
   Eina_Stringshare *str;

   str = eina_stringshare_add("quicklaunch child");
   if (!str) return EINA_FALSE;
   eina_stringshare_del(str);

   if (!ecore_thread_run(_job_run, _job_end, NULL, &state)) return EINA_FALSE;
   ecore_timer_add(3.0, _timeout_cb, NULL);
   ecore_main_loop_begin();
   return state.ran && state.ended;
}

static void
_reply_cb(void *data, const Eldbus_Message *msg,
          Eldbus_Pending *pending EINA_UNUSED)
{
   const char *unused;

   if (!eldbus_message_error_get(msg, &unused, &unused))
     *(Eina_Bool *)data = EINA_TRUE;
   ecore_main_loop_quit();
}

/* The connection the child takes to the bus at address is not the one its
 * parent holds, whose unique name is parent_name, and it works. */
static Eina_Bool
_child_dbus_works(const char *parent_name, const char *address)
{
   Eldbus_Connection *conn;
   Eldbus_Message *msg;
   const char *name;
   Eina_Bool replied = EINA_FALSE;

   if (!eldbus_init()) return EINA_FALSE;
   conn = eldbus_address_connection_get(address);
   if (!conn) return EINA_FALSE;
   msg = eldbus_message_method_call_new(ELDBUS_FDO_BUS, ELDBUS_FDO_PATH,
                                        ELDBUS_FDO_INTERFACE, "GetId");
   if (!eldbus_connection_send(conn, msg, _reply_cb, &replied, 2000))
     return EINA_FALSE;
   ecore_timer_add(3.0, _timeout_cb, NULL);
   ecore_main_loop_begin();
   name = eldbus_connection_unique_name_get(conn);
   return replied && name && strcmp(name, parent_name);
}

/* The main function of a quicklaunch child of the test: argv[1] is the pipe
 * the verdict goes to; argv[2] and argv[3], if given, the name of its parent
 * on a bus and the address of that bus. */
EAPI_MAIN int
elm_main(int argc, char **argv)
{
   char verdict;

   if (argc < 2) return 2;
   if (argc > 3)
     verdict = _child_dbus_works(argv[2], argv[3]) ? 'K' : 'F';
   else
     verdict = _child_works() ? 'K' : 'F';
   if (write(atoi(argv[1]), &verdict, 1) != 1) return 1;
   return 0;
}
