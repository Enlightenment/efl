#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include "ecore_suite.h"

#include <Ecore.h>
#include "ecore_drm2_private.h"

static int _input_shutdown_calls;
static int _manager_close_calls;
static int _manager_disconnect_calls;

EAPI void
elput_input_shutdown(Elput_Manager *manager)
{
   (void)manager;
   _input_shutdown_calls++;
}

EAPI void
elput_manager_close(Elput_Manager *manager, int fd)
{
   (void)manager;
   (void)fd;
   _manager_close_calls++;
}

EAPI void
elput_manager_disconnect(Elput_Manager *manager)
{
   (void)manager;
   _manager_disconnect_calls++;
}

static Eina_Bool
_noop_handler(void *data, int type, void *event)
{
   (void)data;
   (void)type;
   (void)event;
   return ECORE_CALLBACK_RENEW;
}

EFL_START_TEST(ecore_test_drm2_device_close_disconnects_elput)
{
   Ecore_Drm2_Device *device;
   unsigned int event_type;

   _input_shutdown_calls = 0;
   _manager_close_calls = 0;
   _manager_disconnect_calls = 0;

   device = calloc(1, sizeof(*device));
   ck_assert_ptr_nonnull(device);
   device->em = (Elput_Manager *)0x1;
   device->fd = -1;
   device->path = eina_stringshare_add("/dev/dri/card0");
   device->state = calloc(1, sizeof(*device->state));
   event_type = ecore_event_type_new();
   device->active_hdlr = ecore_event_handler_add(event_type, _noop_handler, NULL);
   device->device_change_hdlr =
     ecore_event_handler_add(event_type, _noop_handler, NULL);

   ecore_drm2_device_close(device);

   ck_assert_int_eq(_input_shutdown_calls, 1);
   ck_assert_int_eq(_manager_close_calls, 1);
   ck_assert_int_eq(_manager_disconnect_calls, 1);
}
EFL_END_TEST

void
ecore_test_ecore_drm2_device(TCase *tc)
{
   tcase_add_test(tc, ecore_test_drm2_device_close_disconnects_elput);
}
