#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#define EFL_ACCESS_OBJECT_BETA
#include <Elementary.h>
#include "elm_suite.h"
#ifdef HAVE_FORK
# include "../efl_test_dbus.h"
#endif

EFL_START_TEST(elm_notify_legacy_type_check)
{
   Evas_Object *win, *notify;
   const char *type;

   win = win_add(NULL, "notify", ELM_WIN_BASIC);

   notify = elm_notify_add(win);

   type = elm_object_widget_type_get(notify);
   ck_assert(type != NULL);
   ck_assert(!strcmp(type, "Elm_Notify"));

   type = evas_object_type_get(notify);
   ck_assert(type != NULL);
   ck_assert(!strcmp(type, "elm_notify"));

}
EFL_END_TEST

EFL_START_TEST(elm_atspi_role_get)
{
   Evas_Object *win, *notify;
   Efl_Access_Role role;

   win = win_add(NULL, "notify", ELM_WIN_BASIC);

   notify = elm_notify_add(win);
   role = efl_access_object_role_get(notify);

   ck_assert(role == EFL_ACCESS_ROLE_NOTIFICATION);

}
EFL_END_TEST

#ifdef HAVE_FORK
EFL_START_TEST(elm_sys_notify_servers)
{
   Elm_Sys_Notify *manager;
   int i;

   if (!efl_test_dbus_start())
     {
        fprintf(stderr, "SKIP %s: could not start dbus-daemon\n", __func__);
        efl_test_dbus_stop();
        return;
     }

   manager = elm_sys_notify_singleton_get();
   ck_assert_ptr_ne(manager, NULL);
   for (i = 0; i < 2; i++)
     {
        ck_assert(elm_need_sys_notify());
        ck_assert_int_eq(elm_sys_notify_servers_get(manager), ELM_SYS_NOTIFY_SERVER_DBUS);
        ck_assert(elm_sys_notify_servers_set(manager, ELM_SYS_NOTIFY_SERVER_NONE));
        ck_assert_int_eq(elm_sys_notify_servers_get(manager), ELM_SYS_NOTIFY_SERVER_NONE);
     }
   efl_test_dbus_stop();
}
EFL_END_TEST
#endif

void elm_test_notify(TCase *tc)
{
   tcase_add_test(tc, elm_notify_legacy_type_check);
   tcase_add_test(tc, elm_atspi_role_get);
#ifdef HAVE_FORK
   tcase_add_test(tc, elm_sys_notify_servers);
#endif
}
