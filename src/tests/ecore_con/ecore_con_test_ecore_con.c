#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <stdio.h>

#ifdef _WIN32
# include <evil_private.h> /* setenv unsetenv */
#else
# include <signal.h>
# include <unistd.h>
# include <sys/socket.h>
# include <sys/stat.h>
# include <sys/un.h>
#endif

#include <Ecore.h>
#include <Ecore_Con.h>

#include "ecore_con_suite.h"

char sdata[] = "Server_info";
char cdata[] = "Client_info";

Eina_Bool
_add(void *data, int type EINA_UNUSED, void *ev)
{
   fail_if (type != ECORE_CON_EVENT_CLIENT_ADD &&
            type != ECORE_CON_EVENT_SERVER_ADD);

   /* Server */
   if (type == ECORE_CON_EVENT_CLIENT_ADD)
     {
        Ecore_Con_Event_Client_Add *event = ev;
        double timeout_val = 10, ret;
        void *del_data;

        fail_if (data != (void *) 1);
        fail_if (!event->client);

        fprintf(stderr, "client fd: %d\n",
                ecore_con_client_fd_get(event->client));
        fail_unless(ecore_con_client_fd_get(event->client));

        printf("Client with ip %s, port %d, connected = %d!\n",
               ecore_con_client_ip_get(event->client),
               ecore_con_client_port_get(event->client),
               ecore_con_client_connected_get(event->client));

        ecore_con_client_timeout_set(event->client, timeout_val);
        ret = ecore_con_client_timeout_get(event->client);
        fail_if (!EINA_DBL_EQ(ret, timeout_val));

        ecore_con_client_data_set(event->client, cdata);
        del_data = ecore_con_client_data_get(event->client);
        fail_if (strcmp((char *)del_data, cdata));
     }
   else if (type == ECORE_CON_EVENT_SERVER_ADD)
     {
        Ecore_Con_Event_Server_Add *event = ev;
        const char ping[] = "PING";
        int ret;

        fail_if (data != (void *) 2);
        fail_if (!event->server);
        printf("Server with ip %s, name %s, port %d, connected = %d!\n",
               ecore_con_server_ip_get(event->server),
               ecore_con_server_name_get(event->server),
               ecore_con_server_port_get(event->server),
               ecore_con_server_connected_get(event->server));
        ret = ecore_con_server_send(event->server, ping, sizeof(ping));
        fail_if (ret != sizeof(ping));
        ecore_con_server_flush(event->server);
     }

   return ECORE_CALLBACK_RENEW;
}

Eina_Bool
_del(void *data , int type EINA_UNUSED, void *ev)
{
   void *del_data;

   fail_if (type != ECORE_CON_EVENT_CLIENT_DEL &&
            type != ECORE_CON_EVENT_SERVER_DEL);

   /* Server */
   if (type == ECORE_CON_EVENT_CLIENT_DEL)
     {
        Ecore_Con_Event_Client_Del *event = ev;

        fail_if (data != (void *) 1);
        fail_if (!event->client);

        printf("Lost client with ip %s!\n",
               ecore_con_client_ip_get(event->client));
        fail_if(ecore_con_client_ip_get(event->client));

        printf("Client was connected for %0.3f seconds.\n",
               ecore_con_client_uptime_get(event->client));
        fail_unless(ecore_con_client_uptime_get(event->client));

        del_data = ecore_con_client_del(event->client);
        fail_if (strcmp((char *)del_data, cdata));
     }
   else if (type == ECORE_CON_EVENT_SERVER_DEL)
     {
        Ecore_Con_Event_Server_Del *event = ev;

        fail_if (!event->server);

        fail_if (data != (void *) 2);

        printf("Lost server with ip %s!\n",
                ecore_con_server_ip_get(event->server));
        fail_if(!ecore_con_server_ip_get(event->server));

        ecore_con_server_del(event->server);
     }
   fail ();

   return ECORE_CALLBACK_RENEW;
}

Eina_Bool
_data(void *data, int type EINA_UNUSED, void *ev)
{

   fail_if (type != ECORE_CON_EVENT_CLIENT_DATA &&
            type != ECORE_CON_EVENT_SERVER_DATA);

   /* Server */
   if (type == ECORE_CON_EVENT_CLIENT_DATA)
     {
        Ecore_Con_Event_Client_Data *event = ev;
        const char pong[] = "PONG";
        int ret;

        char fmt[128];
        fail_if (data != (void *) 1);

        snprintf(fmt, sizeof(fmt),
                 "Received %i bytes from client %s port %d:\n"
                 ">>>>>\n"
                 "%%.%is\n"
                 ">>>>>\n",
                 event->size, ecore_con_client_ip_get(event->client),
                 ecore_con_client_port_get(event->client), event->size);

        printf(fmt, event->data);
        fail_if (event->size != sizeof("PING"));
        fail_if (memcmp (event->data, "PING", sizeof("PING")) != 0);

        ret = ecore_con_client_send(event->client, pong, sizeof(pong));
        fail_if (ret != sizeof(pong));
        ecore_con_client_flush(event->client);
     }
   else if (type == ECORE_CON_EVENT_SERVER_DATA)
     {
        Ecore_Con_Event_Server_Data *event = ev;
        char fmt[128];

        fail_if (data != (void *) 2);

        snprintf(fmt, sizeof(fmt),
                 "Received %i bytes from server:\n"
                 ">>>>>\n"
                 "%%.%is\n"
                 ">>>>>\n",
                 event->size, event->size);

        printf(fmt, event->data);
        fail_if (event->size != sizeof("PONG"));
        fail_if (memcmp (event->data, "PONG", sizeof("PONG")) != 0);
        ecore_main_loop_quit();
     }

   return ECORE_CALLBACK_RENEW;
}

Eina_Bool
_dns_add_del(void *data, int type EINA_UNUSED, void *ev EINA_UNUSED)
{
   Eina_Bool *err_check = data;
   *err_check = EINA_FALSE;
   ecore_main_loop_quit();
   return ECORE_CALLBACK_RENEW;
}

Eina_Bool
_dns_err(void *data, int type EINA_UNUSED, void *ev EINA_UNUSED)
{
   Eina_Bool *err_check = data;
   *err_check = EINA_TRUE;
   return ECORE_CALLBACK_RENEW;
}

void _ecore_con_server_client_tests(Ecore_Con_Type compl_type, const char *name, Eina_Bool is_ssl, int server_port)
{
   Ecore_Con_Server *server = NULL;
   Ecore_Con_Server *client, *client2;
   Ecore_Con_Client *cl;
   const Eina_List *clients, *l;
   Ecore_Event_Handler *handlers[6];
   void *server_data = malloc (1);
   void *client_data = malloc (1);
   double timeout_val = 10, timeout_ret;
   int ret;
   void *del_ret;
   const char *server_name;

   handlers[0] = ecore_event_handler_add(ECORE_CON_EVENT_CLIENT_ADD,
                                         _add, (void *) 1);
   fail_if(handlers[0] == NULL);
   handlers[1] = ecore_event_handler_add(ECORE_CON_EVENT_CLIENT_DEL,
                                         _del, (void *) 1);
   fail_if(handlers[1] == NULL);
   handlers[2] = ecore_event_handler_add(ECORE_CON_EVENT_CLIENT_DATA,
                                         _data, (void *) 1);
   fail_if(handlers[2] == NULL);

   handlers[3] = ecore_event_handler_add(ECORE_CON_EVENT_SERVER_ADD,
                                         _add, (void *) 2);
   fail_if(handlers[3] == NULL);
   handlers[4] = ecore_event_handler_add(ECORE_CON_EVENT_SERVER_DEL,
                                         _del, (void *) 2);
   fail_if(handlers[4] == NULL);
   handlers[5] = ecore_event_handler_add(ECORE_CON_EVENT_SERVER_DATA,
                                         _data, (void *) 2);
   fail_if(handlers[5] == NULL);

   server = ecore_con_server_add(compl_type, name, server_port,
                                 server_data);
   fail_if (server == NULL);

   if (is_ssl)
     {
        fail_unless(ecore_con_ssl_server_cert_add(server, TESTS_SRC_DIR"/server.pem"));
        fail_unless(ecore_con_ssl_server_privkey_add(server, TESTS_SRC_DIR"/server.key"));
     }

   del_ret = ecore_con_server_data_get(server);
   fail_if (del_ret != server_data);

   del_ret = ecore_con_server_data_set(server, sdata);
   fail_if (del_ret != server_data);

   fail_if (!ecore_con_server_connected_get(server));

   ecore_con_server_timeout_set(server, timeout_val);
   timeout_ret = ecore_con_server_timeout_get(server);
   fail_if (!EINA_DBL_EQ(timeout_ret, timeout_val));

   ret = ecore_con_server_port_get(server);
   fail_if (ret != server_port);

   ecore_con_server_client_limit_set(server, 1, 0);

   client = ecore_con_server_connect(compl_type, name, server_port,
                                     client_data);
   fail_if (client == NULL);

   client2 = ecore_con_server_connect(compl_type, name, server_port,
                                     client_data);
   fail_if (client2 == NULL);

   if (is_ssl)
     {
        fail_unless(ecore_con_ssl_server_cafile_add(server, TESTS_SRC_DIR"/server.pem"));
        server_name = ecore_con_ssl_server_verify_name_get(server);
        ecore_con_ssl_server_verify_name_set(server,server_name);
        ecore_con_ssl_server_verify_basic(server);
        ecore_con_ssl_server_verify(server);
     }

   ecore_main_loop_begin();

   fprintf(stderr, "server fd for client 1: %d\n",
           ecore_con_server_fd_get(client));
   fail_unless(ecore_con_server_fd_get(client));

   fprintf(stderr, "server fd for client 2: %d\n",
           ecore_con_server_fd_get(client2));
   fail_unless(ecore_con_server_fd_get(client2));

   clients = ecore_con_server_clients_get(server);
   printf("Clients connected to this server when exiting: %d\n",
          eina_list_count(clients));
   EINA_LIST_FOREACH(clients, l, cl)
     {
        printf("%s\n", ecore_con_client_ip_get(cl));
     }

   printf("Server was up for %0.3f seconds\n",
          ecore_con_server_uptime_get(server));

   del_ret = ecore_con_server_del(client2);
   fail_if (del_ret != client_data);

   del_ret = ecore_con_server_del(server);
   fail_if (strcmp((char *)del_ret, sdata));
   free (server_data);
   server_data = NULL;

   del_ret = ecore_con_server_del(client);
   fail_if (del_ret != client_data);
   free (client_data);
   client_data = NULL;

   del_ret = ecore_event_handler_del (handlers[0]);
   fail_if (del_ret != (void *) 1);
   del_ret = ecore_event_handler_del (handlers[1]);
   fail_if (del_ret != (void *) 1);
   del_ret = ecore_event_handler_del (handlers[2]);
   fail_if (del_ret != (void *) 1);

   del_ret = ecore_event_handler_del (handlers[3]);
   fail_if (del_ret != (void *) 2);
   del_ret = ecore_event_handler_del (handlers[4]);
   fail_if (del_ret != (void *) 2);
   del_ret = ecore_event_handler_del (handlers[5]);
   fail_if (del_ret != (void *) 2);
}

EFL_START_TEST(ecore_test_ecore_con_local_user)
{
   _ecore_con_server_client_tests(ECORE_CON_LOCAL_USER, "test_sock", EINA_FALSE, 12345);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_con_local_user_home)
{
   const char *xdg_runtime_dir = getenv("XDG_RUNTIME_DIR");

   unsetenv("XDG_RUNTIME_DIR");
   _ecore_con_server_client_tests(ECORE_CON_LOCAL_USER, "test_soc", EINA_FALSE, 12345);
   if (xdg_runtime_dir) setenv("XDG_RUNTIME_DIR", xdg_runtime_dir, 1);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_con_local_user_tmp)
{
   const char *xdg_runtime_dir = getenv("XDG_RUNTIME_DIR");
   const char *homedir = getenv("HOME");

   unsetenv("XDG_RUNTIME_DIR");
   unsetenv("HOME");
   _ecore_con_server_client_tests(ECORE_CON_LOCAL_USER, "test_sock", EINA_FALSE, 12345);
   if (homedir) setenv("HOME", homedir, 1);
   if (xdg_runtime_dir) setenv("XDG_RUNTIME_DIR", xdg_runtime_dir, 1);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_con_local_user_none)
{
   const char *xdg_runtime_dir = getenv("XDG_RUNTIME_DIR");
   const char *homedir = getenv("HOME");
   const char *tmp = getenv("TMPDIR");

   unsetenv("XDG_RUNTIME_DIR");
   unsetenv("HOME");
   unsetenv("TMPDIR");
   _ecore_con_server_client_tests(ECORE_CON_LOCAL_USER, "test_sock", EINA_FALSE, 12345);
   if (tmp) setenv("TMPDIR", tmp, 1);
   if (homedir) setenv("HOME", homedir, 1);
   if (xdg_runtime_dir) setenv("XDG_RUNTIME_DIR", xdg_runtime_dir, 1);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_con_local_system)
{
   _ecore_con_server_client_tests(ECORE_CON_LOCAL_SYSTEM, "test_sock", EINA_FALSE, 12345);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_con_local_system_fullpath)
{
   _ecore_con_server_client_tests(ECORE_CON_LOCAL_SYSTEM, "/tmp/test_sock", EINA_FALSE, 12345);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_con_local_system_negport)
{
   _ecore_con_server_client_tests(ECORE_CON_LOCAL_SYSTEM, "test_sock", EINA_FALSE, -6);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_con_local_system_negport_fullpath)
{
   _ecore_con_server_client_tests(ECORE_CON_LOCAL_SYSTEM, "/tmp/test_sock", EINA_FALSE, -6);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_con_local_abstract)
{
   _ecore_con_server_client_tests(ECORE_CON_LOCAL_ABSTRACT, "test_sock", EINA_FALSE, 12345);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_con_remote_tcp)
{
   _ecore_con_server_client_tests(ECORE_CON_REMOTE_TCP, "127.0.0.1", EINA_FALSE, 12345);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_con_remote_nodelay)
{
   _ecore_con_server_client_tests(ECORE_CON_REMOTE_NODELAY, "127.0.0.1", EINA_FALSE, 12345);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_con_remote_tcp_tls)
{
   _ecore_con_server_client_tests(ECORE_CON_REMOTE_TCP | ECORE_CON_USE_TLS, "127.0.0.1", EINA_TRUE, 12345);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_con_remote_tcp_tls_load_cert)
{
   _ecore_con_server_client_tests(ECORE_CON_REMOTE_TCP | ECORE_CON_USE_TLS | ECORE_CON_LOAD_CERT, "127.0.0.1", EINA_TRUE, 12345);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_con_remote_tcp_mixed)
{
   _ecore_con_server_client_tests(ECORE_CON_REMOTE_TCP | ECORE_CON_USE_MIXED, "127.0.0.1", EINA_TRUE, 12345);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_con_remote_tcp_mixed_load_cert)
{
   _ecore_con_server_client_tests(ECORE_CON_REMOTE_TCP | ECORE_CON_USE_MIXED | ECORE_CON_LOAD_CERT, "127.0.0.1", EINA_TRUE, 12345);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_con_remote_nodelay_tls)
{
   _ecore_con_server_client_tests(ECORE_CON_REMOTE_NODELAY | ECORE_CON_USE_TLS, "127.0.0.1", EINA_TRUE, 12345);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_con_remote_nodelay_tls_load_cert)
{
   _ecore_con_server_client_tests(ECORE_CON_REMOTE_NODELAY | ECORE_CON_USE_TLS | ECORE_CON_LOAD_CERT, "127.0.0.1", EINA_TRUE, 12345);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_con_remote_nodelay_mixed)
{
   _ecore_con_server_client_tests(ECORE_CON_REMOTE_NODELAY | ECORE_CON_USE_MIXED, "127.0.0.1", EINA_TRUE, 12345);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_con_remote_nodelay_mixed_load_cert)
{
   _ecore_con_server_client_tests(ECORE_CON_REMOTE_NODELAY | ECORE_CON_USE_MIXED | ECORE_CON_LOAD_CERT, "127.0.0.1", EINA_TRUE, 12345);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_con_ssl_available)
{
   int ret = ecore_con_ssl_available_get();
#ifdef HAVE_OPENSSL
   fail_if(ret != 2);
#else
   fail_if(!ret);
#endif
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_con_dns)
{
   Ecore_Con_Server *client;
   Ecore_Event_Handler *e_err;
   Ecore_Event_Handler *e_del;
   Ecore_Event_Handler *e_add;
   Eina_Bool err_check = EINA_FALSE;

   e_add = ecore_event_handler_add(ECORE_CON_EVENT_SERVER_ADD, _dns_add_del, (void *) &err_check);
   e_err = ecore_event_handler_add(ECORE_CON_EVENT_SERVER_ERROR, _dns_err, (void *) &err_check);
   /* For timeout */
   e_del = ecore_event_handler_add(ECORE_CON_EVENT_SERVER_DEL, _dns_add_del, (void *) &err_check);

   client = ecore_con_server_connect(ECORE_CON_REMOTE_TCP,
                                     "wongsub.wrongdns.lan", 1234, NULL);
   fail_if (client == NULL);
   ecore_con_server_timeout_set(client, 1.0); // No point for a long timeout as we know it is wrong

   ecore_main_loop_begin();
   fail_if (err_check != EINA_FALSE);
   fail_if (ecore_event_handler_del(e_err) != (void *) &err_check);
   fail_if (ecore_event_handler_del(e_del) != (void *) &err_check);
   fail_if (ecore_event_handler_del(e_add) != (void *) &err_check);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_con_shutdown_bef_init)
{
   int ret = ecore_con_shutdown();
   fail_if(ret != 0);

   ret = ecore_con_shutdown();
   fail_if(ret != 0);

   ecore_con_init();
}
EFL_END_TEST

static void
_lookup_done_cb(const char *canonname, const char *ip, struct sockaddr *addr, int addrlen, void *data)
{
   fail_if(strncmp(canonname,(char *)data, strlen((char *)data)));

   fprintf(stderr, "canonname = %s\n", canonname);
   fprintf(stderr, "ip = %s\n", ip);
   fprintf(stderr, "addr = %p\n", addr);
   fprintf(stderr, "addrlen = %d\n", addrlen);

   ecore_main_loop_quit();
}

EFL_START_TEST(ecore_test_ecore_con_dns_lookup)
{
   const char link[] = "www.google.com";

   fail_unless(ecore_con_lookup(link, _lookup_done_cb, link));

   ecore_main_loop_begin();
}
EFL_END_TEST

/* Deleting a dialer cancels its connect job, at any point of it as the
 * growing delays spread the deletions: the job may be inside getaddrinfo().
 * The empty proxy keeps the job from waiting for the libproxy helper. */
EFL_START_TEST(ecore_test_efl_net_dialer_tcp_del_while_resolving)
{
   int i;

   for (i = 0; i < 300; i++)
     {
        Eo *dialer;
        double start;

        dialer = efl_add(EFL_NET_DIALER_TCP_CLASS, efl_main_loop_get(),
                         efl_net_dialer_proxy_set(efl_added, ""));
        ck_assert_int_eq(efl_net_dialer_dial(dialer, "127.0.0.1:1"), 0);
        /* spin without iterating the main loop: the delete lands while the job resolves */
        start = ecore_time_get() + (i / 1000000.0);
        while (ecore_time_get() < start)
          {
          }

        start = ecore_time_get();
        efl_del(dialer);
        ck_assert_msg((ecore_time_get() - start) < 0.5,
                      "deleting dialer %d waited for its job", i);
     }
}
EFL_END_TEST

#ifdef EFL_NET_SERVER_UNIX_CLASS
/* A socket file nobody listens on: bound, then closed without being removed. */
static void
_stale_socket_make(const char *path)
{
   struct sockaddr_un addr = { .sun_family = AF_UNIX };
   int fd;

   snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", path);
   fd = socket(AF_UNIX, SOCK_STREAM, 0);
   ck_assert_int_ge(fd, 0);
   ck_assert_int_eq(bind(fd, (struct sockaddr *)&addr, sizeof(addr)), 0);
   close(fd);
}

/* A socket file left by a server that is gone is in the way of a new one:
 * the new server removes it and serves at its path. */
EFL_START_TEST(ecore_test_efl_net_server_unix_stale_socket)
{
   struct sockaddr_un addr = { .sun_family = AF_UNIX };
   Eo *server;

   snprintf(addr.sun_path, sizeof(addr.sun_path), "%s/ecore_con_stale_%d",
            eina_environment_tmp_get(), (int)getpid());
   unlink(addr.sun_path);
   _stale_socket_make(addr.sun_path);

   server = efl_add(EFL_NET_SERVER_UNIX_CLASS, efl_main_loop_get());
   ck_assert_int_eq(efl_net_server_serve(server, addr.sun_path), 0);
   ck_assert(efl_net_server_serving_get(server));
   efl_del(server);
   unlink(addr.sun_path);
}
EFL_END_TEST

/* What is in the way and cannot be removed makes serve() fail, without
 * trying again and again: the alarm ends a test that hangs. ecore catches
 * SIGALRM, so the test puts the default action back while it waits. */
static void
_serve_fails_in_the_way(const char *path)
{
   struct sigaction sa = { .sa_handler = SIG_DFL };
   struct sigaction old_sa;
   Eo *server;

   server = efl_add(EFL_NET_SERVER_UNIX_CLASS, efl_main_loop_get());
   sigemptyset(&sa.sa_mask);
   ck_assert_int_eq(sigaction(SIGALRM, &sa, &old_sa), 0);
   alarm(10);
   ck_assert_int_ne(efl_net_server_serve(server, path), 0);
   alarm(0);
   sigaction(SIGALRM, &old_sa, NULL);
   ck_assert(!efl_net_server_serving_get(server));
   efl_del(server);
}

EFL_START_TEST(ecore_test_efl_net_server_unix_dir_in_the_way)
{
   char path[PATH_MAX];

   snprintf(path, sizeof(path), "%s/ecore_con_dir_%d",
            eina_environment_tmp_get(), (int)getpid());
   ck_assert_int_eq(mkdir(path, 0700), 0);
   _serve_fails_in_the_way(path);
   ck_assert_int_eq(rmdir(path), 0);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_efl_net_server_unix_stale_socket_kept)
{
   char dir[PATH_MAX];
   char path[PATH_MAX + 16];

   /* root removes files from any dir */
   if (geteuid() == 0) return;
   snprintf(dir, sizeof(dir), "%s/ecore_con_ro_%d",
            eina_environment_tmp_get(), (int)getpid());
   ck_assert_int_eq(mkdir(dir, 0700), 0);
   snprintf(path, sizeof(path), "%s/sock", dir);
   _stale_socket_make(path);
   ck_assert_int_eq(chmod(dir, 0500), 0);
   _serve_fails_in_the_way(path);
   chmod(dir, 0700);
   ck_assert_int_eq(unlink(path), 0);
   ck_assert_int_eq(rmdir(dir), 0);
}
EFL_END_TEST

/* A path that does not fit in a sockaddr_un is refused, plain or abstract,
 * and is not copied into one. */
EFL_START_TEST(ecore_test_efl_net_server_unix_path_too_long)
{
   char path[512];
   char abstract[512 + 16];
   Eo *server;
   int len;

   len = snprintf(path, sizeof(path), "%s/", eina_environment_tmp_get());
   memset(path + len, 'x', sizeof(path) - len - 1);
   path[sizeof(path) - 1] = '\0';
   snprintf(abstract, sizeof(abstract), "abstract:%s", path);

   server = efl_add(EFL_NET_SERVER_UNIX_CLASS, efl_main_loop_get());
   ck_assert_int_eq(efl_net_server_serve(server, path),
                    EFL_NET_ERROR_COULDNT_RESOLVE_HOST);
   ck_assert(!efl_net_server_serving_get(server));
   efl_del(server);

   server = efl_add(EFL_NET_SERVER_UNIX_CLASS, efl_main_loop_get());
   ck_assert_int_eq(efl_net_server_serve(server, abstract),
                    EFL_NET_ERROR_COULDNT_RESOLVE_HOST);
   ck_assert(!efl_net_server_serving_get(server));
   efl_del(server);
}
EFL_END_TEST
#endif

#ifdef _WIN32
static void
_client_keep_cb(void *data, const Efl_Event *event)
{
   Eo **client = data;

   *client = efl_ref(event->info);
}

static void
_dialer_count_cb(void *data, const Efl_Event *event EINA_UNUSED)
{
   int *count = data;

   (*count)++;
}

/* The clients a server at its limit has yet to accept are not refused. */
EFL_START_TEST(ecore_test_efl_net_server_tcp_clients_wait)
{
   Eo *server, *client = NULL, *dialers[4];
   int connected = 0, refused = 0;
   int i;

   server = efl_add(EFL_NET_SERVER_TCP_CLASS, efl_main_loop_get(),
                    efl_net_server_clients_limit_set(efl_added, 1, EINA_FALSE),
                    efl_event_callback_add(efl_added, EFL_NET_SERVER_EVENT_CLIENT_ADD, _client_keep_cb, &client));
   ck_assert_int_eq(efl_net_server_serve(server, "127.0.0.1:0"), 0);
   for (i = 0; i < 4; i++)
     {
        dialers[i] = efl_add(EFL_NET_DIALER_TCP_CLASS, efl_main_loop_get(),
                             efl_net_dialer_proxy_set(efl_added, ""),
                             efl_event_callback_add(efl_added, EFL_NET_DIALER_EVENT_DIALER_CONNECTED, _dialer_count_cb, &connected),
                             efl_event_callback_add(efl_added, EFL_NET_DIALER_EVENT_DIALER_ERROR, _dialer_count_cb, &refused));
        ck_assert_int_eq(efl_net_dialer_dial(dialers[i], efl_net_server_address_get(server)), 0);
     }
   while (((connected + refused) < 4) || (!client)) ecore_main_loop_iterate();
   ck_assert_int_eq(refused, 0);

   for (i = 0; i < 4; i++)
     {
        efl_del(dialers[i]);
     }
   efl_unref(client);
   efl_del(server);
}
EFL_END_TEST
#endif

#ifdef EFL_NET_SERVER_WINDOWS_CLASS
static void
_error_get_cb(void *data, const Efl_Event *event)
{
   Eina_Error *err = event->info;

   *((Eina_Error *)data) = *err;
   ecore_main_loop_quit();
}

static void
_connected_cb(void *data EINA_UNUSED, const Efl_Event *event EINA_UNUSED)
{
   ck_abort_msg("connected to a busy pipe");
}

/* A dialer waits for a busy pipe, no longer than it is told to. */
EFL_START_TEST(ecore_test_efl_net_dialer_windows_busy_timeout)
{
   char address[64], path[128];
   Eina_Error err = 0;
   HANDLE server, client;
   Eo *dialer;

   snprintf(address, sizeof(address), "ecore_con_busy_%d", (int)getpid());
   snprintf(path, sizeof(path), "\\\\.\\pipe\\%s", address);
   server = CreateNamedPipe(path, PIPE_ACCESS_DUPLEX, PIPE_TYPE_BYTE, 1, 64, 64, 0, NULL);
   ck_assert(server != INVALID_HANDLE_VALUE);
   client = CreateFile(path, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
   ck_assert(client != INVALID_HANDLE_VALUE);

   dialer = efl_add(EFL_NET_DIALER_WINDOWS_CLASS, efl_main_loop_get(),
                    efl_net_dialer_timeout_dial_set(efl_added, 0.1),
                    efl_event_callback_add(efl_added, EFL_NET_DIALER_EVENT_DIALER_ERROR, _error_get_cb, &err),
                    efl_event_callback_add(efl_added, EFL_NET_DIALER_EVENT_DIALER_CONNECTED, _connected_cb, NULL));
   ck_assert_int_eq(efl_net_dialer_dial(dialer, address), 0);
   ecore_main_loop_begin();
   ck_assert_int_eq(err, ETIMEDOUT);

   efl_del(dialer);
   CloseHandle(client);
   CloseHandle(server);
}
EFL_END_TEST

static void
_server_error_cb(void *data EINA_UNUSED, const Efl_Event *event)
{
   Eina_Error *err = event->info;

   ck_abort_msg("server error: %s", eina_error_msg_get(*err));
}

/* Nothing of a deleted server keeps its address taken. */
EFL_START_TEST(ecore_test_efl_net_server_windows_address_free_after_del)
{
   char address[64];
   int i;

   snprintf(address, sizeof(address), "ecore_con_reuse_%d", (int)getpid());
   for (i = 0; i < 2; i++)
     {
        Eo *server;

        server = efl_add(EFL_NET_SERVER_WINDOWS_CLASS, efl_main_loop_get(),
                         efl_event_callback_add(efl_added, EFL_NET_SERVER_EVENT_SERVER_ERROR, _server_error_cb, NULL));
        ck_assert_int_eq(efl_net_server_serve(server, address), 0);
        efl_del(server);
     }
}
EFL_END_TEST

/* A deleted dialer disconnects, without being told to close. */
EFL_START_TEST(ecore_test_efl_net_dialer_windows_del_closes)
{
   char address[64], path[128];
   HANDLE server;
   Eo *dialer;

   snprintf(address, sizeof(address), "ecore_con_del_%d", (int)getpid());
   snprintf(path, sizeof(path), "\\\\.\\pipe\\%s", address);
   server = CreateNamedPipe(path, PIPE_ACCESS_DUPLEX, PIPE_TYPE_BYTE, 1, 64, 64, 0, NULL);
   ck_assert(server != INVALID_HANDLE_VALUE);

   dialer = efl_add(EFL_NET_DIALER_WINDOWS_CLASS, efl_main_loop_get());
   ck_assert_int_eq(efl_net_dialer_dial(dialer, address), 0);
   ck_assert(PeekNamedPipe(server, NULL, 0, NULL, NULL, NULL));
   efl_del(dialer);
   ck_assert(!PeekNamedPipe(server, NULL, 0, NULL, NULL, NULL));

   CloseHandle(server);
}
EFL_END_TEST

static void *
_slow_reader(void *data, Eina_Thread t EINA_UNUSED)
{
   HANDLE pipe = data;
   char buf[8] = "";
   DWORD len = 0;

   Sleep(1000);
   if ((!ReadFile(pipe, buf, sizeof(buf), &len, NULL)) || (len != 4)) return NULL;
   return (void *)(uintptr_t)!memcmp(buf, "PING", 4);
}

/* Closing does not wait for the peer to read, which still gets everything. */
EFL_START_TEST(ecore_test_efl_net_socket_windows_close_unread)
{
   char address[64], path[128];
   Eina_Slice slice = EINA_SLICE_STR_LITERAL("PING");
   Eina_Thread reader;
   HANDLE server;
   Eo *dialer;
   double start;

   snprintf(address, sizeof(address), "ecore_con_unread_%d", (int)getpid());
   snprintf(path, sizeof(path), "\\\\.\\pipe\\%s", address);
   server = CreateNamedPipe(path, PIPE_ACCESS_DUPLEX, PIPE_TYPE_BYTE, 1, 64, 64, 0, NULL);
   ck_assert(server != INVALID_HANDLE_VALUE);

   dialer = efl_add(EFL_NET_DIALER_WINDOWS_CLASS, efl_main_loop_get());
   ck_assert_int_eq(efl_net_dialer_dial(dialer, address), 0);
   ck_assert_int_eq(efl_io_writer_write(dialer, &slice, NULL), 0);
   ck_assert(eina_thread_create(&reader, EINA_THREAD_NORMAL, -1, _slow_reader, server));

   start = ecore_time_get();
   ck_assert_int_eq(efl_io_closer_close(dialer), 0);
   ck_assert_msg((ecore_time_get() - start) < 0.5, "close waited for the peer");
   ck_assert_ptr_ne(eina_thread_join(reader), NULL);

   efl_del(dialer);
   CloseHandle(server);
}
EFL_END_TEST

/* What a server wrote to a client before it closed it is still there to read. */
EFL_START_TEST(ecore_test_efl_net_server_windows_client_close_unread)
{
   char address[64], path[128], buf[8] = "";
   Eina_Slice slice = EINA_SLICE_STR_LITERAL("PONG");
   Eo *server, *client = NULL;
   HANDLE peer;
   DWORD len = 0;

   snprintf(address, sizeof(address), "ecore_con_pong_%d", (int)getpid());
   snprintf(path, sizeof(path), "\\\\.\\pipe\\%s", address);
   server = efl_add(EFL_NET_SERVER_WINDOWS_CLASS, efl_main_loop_get(),
                    efl_event_callback_add(efl_added, EFL_NET_SERVER_EVENT_CLIENT_ADD, _client_keep_cb, &client));
   ck_assert_int_eq(efl_net_server_serve(server, address), 0);
   peer = CreateFile(path, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
   ck_assert(peer != INVALID_HANDLE_VALUE);
   while (!client) ecore_main_loop_iterate();

   ck_assert_int_eq(efl_io_writer_write(client, &slice, NULL), 0);
   ck_assert_int_eq(efl_io_closer_close(client), 0);
   ck_assert(ReadFile(peer, buf, sizeof(buf), &len, NULL));
   ck_assert_int_eq(len, 4);
   ck_assert(!memcmp(buf, "PONG", 4));

   CloseHandle(peer);
   efl_unref(client);
   efl_del(server);
}
EFL_END_TEST

static void
_client_rejected_cb(void *data, const Efl_Event *event EINA_UNUSED)
{
   int *rejected = data;

   (*rejected)++;
   ecore_main_loop_quit();
}

static Eina_Bool
_loop_quit_cb(void *data EINA_UNUSED)
{
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

/* Each client over the limit is rejected: the pipe does not run out of
 * instances to tell them so. */
EFL_START_TEST(ecore_test_efl_net_server_windows_clients_limit)
{
   char address[64];
   Eo *server, *client = NULL, *dialers[3];
   Ecore_Timer *timeout;
   int rejected = 0;
   int i;

   snprintf(address, sizeof(address), "ecore_con_limit_%d", (int)getpid());
   server = efl_add(EFL_NET_SERVER_WINDOWS_CLASS, efl_main_loop_get(),
                    efl_net_server_clients_limit_set(efl_added, 1, EINA_TRUE),
                    efl_event_callback_add(efl_added, EFL_NET_SERVER_EVENT_CLIENT_ADD, _client_keep_cb, &client),
                    efl_event_callback_add(efl_added, EFL_NET_SERVER_EVENT_CLIENT_REJECTED, _client_rejected_cb, &rejected));
   ck_assert_int_eq(efl_net_server_serve(server, address), 0);

   for (i = 0; i < 3; i++)
     {
        dialers[i] = efl_add(EFL_NET_DIALER_WINDOWS_CLASS, efl_main_loop_get());
        ck_assert_int_eq(efl_net_dialer_dial(dialers[i], address), 0);
     }
   timeout = ecore_timer_add(5.0, _loop_quit_cb, NULL);
   for (i = 0; i < 2; i++)
     {
        ecore_main_loop_begin();
     }
   ck_assert_int_eq(rejected, 2);
   ck_assert_int_eq(efl_net_server_clients_count_get(server), 1);

   ecore_timer_del(timeout);
   for (i = 0; i < 3; i++)
     {
        efl_del(dialers[i]);
     }
   efl_unref(client);
   efl_del(server);
}
EFL_END_TEST
#endif

void ecore_con_test_ecore_con(TCase *tc)
{
   tcase_add_test(tc, ecore_test_ecore_con_local_user);
   tcase_add_test(tc, ecore_test_ecore_con_local_user_home);
   tcase_add_test(tc, ecore_test_ecore_con_local_user_tmp);
   tcase_add_test(tc, ecore_test_ecore_con_local_user_none);
   tcase_add_test(tc, ecore_test_ecore_con_local_system);
   tcase_add_test(tc, ecore_test_ecore_con_local_system_fullpath);
   tcase_add_test(tc, ecore_test_ecore_con_local_system_negport);
   tcase_add_test(tc, ecore_test_ecore_con_local_system_negport_fullpath);
   tcase_add_test(tc, ecore_test_ecore_con_local_abstract);
#ifdef EFL_NET_SERVER_UNIX_CLASS
   tcase_add_test(tc, ecore_test_efl_net_server_unix_stale_socket);
   tcase_add_test(tc, ecore_test_efl_net_server_unix_dir_in_the_way);
   tcase_add_test(tc, ecore_test_efl_net_server_unix_stale_socket_kept);
   tcase_add_test(tc, ecore_test_efl_net_server_unix_path_too_long);
#endif
#ifdef _WIN32
   tcase_add_test(tc, ecore_test_efl_net_server_tcp_clients_wait);
#endif
#ifdef EFL_NET_SERVER_WINDOWS_CLASS
   tcase_add_test(tc, ecore_test_efl_net_dialer_windows_busy_timeout);
   tcase_add_test(tc, ecore_test_efl_net_server_windows_address_free_after_del);
   tcase_add_test(tc, ecore_test_efl_net_dialer_windows_del_closes);
   tcase_add_test(tc, ecore_test_efl_net_socket_windows_close_unread);
   tcase_add_test(tc, ecore_test_efl_net_server_windows_client_close_unread);
   tcase_add_test(tc, ecore_test_efl_net_server_windows_clients_limit);
#endif
   tcase_add_test(tc, ecore_test_ecore_con_remote_tcp);
   tcase_add_test(tc, ecore_test_ecore_con_remote_tcp_tls);
   tcase_add_test(tc, ecore_test_ecore_con_remote_tcp_tls_load_cert);
   tcase_add_test(tc, ecore_test_ecore_con_remote_tcp_mixed);
   tcase_add_test(tc, ecore_test_ecore_con_remote_tcp_mixed_load_cert);
   tcase_add_test(tc, ecore_test_ecore_con_remote_nodelay);
   tcase_add_test(tc, ecore_test_ecore_con_remote_nodelay_tls);
   tcase_add_test(tc, ecore_test_ecore_con_remote_nodelay_tls_load_cert);
   tcase_add_test(tc, ecore_test_ecore_con_remote_nodelay_mixed);
   tcase_add_test(tc, ecore_test_ecore_con_remote_nodelay_mixed_load_cert);
   tcase_add_test(tc, ecore_test_ecore_con_ssl_available);
   tcase_add_test(tc, ecore_test_ecore_con_dns);
   tcase_add_test(tc, ecore_test_ecore_con_dns_lookup);
   tcase_add_test(tc, ecore_test_efl_net_dialer_tcp_del_while_resolving);
   tcase_add_test(tc, ecore_test_ecore_con_shutdown_bef_init);
}
