#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include "eldbus_suite.h"
#include "../efl_check.h"
#include <Eldbus.h>
#ifdef _WIN32
# include "../efl_test_dbus_win32.h"
#endif

static const Efl_Test_Case etc[] = {
  { "eldbus_init", eldbus_test_eldbus_init },
  { "eldbus_model", eldbus_test_eldbus_model },
  { "eldbus_connection_model", eldbus_test_eldbus_connection_model },
  { "eldbus_object_model", eldbus_test_eldbus_object_model },
  { "eldbus_proxy_model", eldbus_test_eldbus_proxy_model },
  { "eldbus_test_fake_server_eldbus_proxy_model", eldbus_test_fake_server_eldbus_proxy_model },
  { "eldbus_method_model", eldbus_test_eldbus_method_model },
  { "eldbus_signal_model", eldbus_test_eldbus_signal_model },
  { "eldbus_test_eldbus_object", eldbus_test_eldbus_object },
  { "eldbus_test_eldbus_message", eldbus_test_eldbus_message },
  { "eldbus_test_eldbus_signal_handler", eldbus_test_eldbus_signal_handler },
  { "eldbus_test_eldbus_proxy", eldbus_test_eldbus_proxy },
  { "eldbus_test_eldbus_pending_cancel", eldbus_test_eldbus_pending_cancel },
  { "eldbus_test_eldbus_fork", eldbus_test_eldbus_fork },
  { NULL, NULL }
};

SUITE_INIT(eldbus)
{
   ck_assert_int_eq(eldbus_init(), 1);
}

SUITE_SHUTDOWN(eldbus)
{
   //T6814
   ck_assert_int_eq(eldbus_shutdown(), 0);
}

int
main(int argc, char **argv)
{
   int failed_count;

   if (!_efl_test_option_disp(argc, argv, etc))
     return 0;

#ifdef NEED_RUN_IN_TREE
   putenv("EFL_RUN_IN_TREE=1");
#endif

#ifdef _WIN32
   if (!efl_test_dbus_suite_start())
     {
        fprintf(stderr, "no dbus-daemon could start\n");
        return EXIT_FAILURE;
     }
#endif

   failed_count = _efl_suite_build_and_run(argc - 1, (const char **)argv + 1,
                                           "Eldbus", etc, SUITE_INIT_FN(eldbus), SUITE_SHUTDOWN_FN(eldbus));

   return (failed_count == 0) ? EXIT_SUCCESS : EXIT_FAILURE;
}
