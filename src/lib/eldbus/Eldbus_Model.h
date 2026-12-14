#ifndef _ELDBUS_MODEL_H
#define _ELDBUS_MODEL_H

#include <Eldbus.h>
#include <Eo.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The model classes are not behind EFL_BETA_API_SUPPORT. Only their members
   that take a C handle are, each one on its own. */
#include <Efl.h>
#include <eldbus_model.eo.h>
#include <eldbus_connection_model.eo.h>
#include <eldbus_object_model.eo.h>
#include <eldbus_proxy_model.eo.h>
#include <eldbus_arguments_model.eo.h>
#include <eldbus_method_model.eo.h>
#include <eldbus_signal_model.eo.h>

#ifdef __cplusplus
}
#endif

#endif
