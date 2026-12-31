#ifndef _ELDBUS_SUITE_H
#define _ELDBUS_SUITE_H

#include <check.h>
#include "../efl_check.h"
void eldbus_test_eldbus_init(TCase *tc);
void eldbus_test_eldbus_model(TCase *tc);
void eldbus_test_eldbus_connection_model(TCase *tc);
void eldbus_test_eldbus_object_model(TCase *tc);
void eldbus_test_eldbus_proxy_model(TCase *tc);
void eldbus_test_fake_server_eldbus_proxy_model(TCase *tc);
void eldbus_test_eldbus_method_model(TCase *tc);
void eldbus_test_eldbus_signal_model(TCase *tc);
void eldbus_test_eldbus_object(TCase *tc);
void eldbus_test_eldbus_message(TCase *tc);
void eldbus_test_eldbus_signal_handler(TCase *tc);
void eldbus_test_eldbus_proxy(TCase *tc);
void eldbus_test_eldbus_pending_cancel(TCase *tc);
void eldbus_test_eldbus_fork(TCase *tc);
#endif
