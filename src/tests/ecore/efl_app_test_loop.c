#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <stdio.h>
#include <signal.h>
#include <unistd.h>
#include "eo_internal.h"
#define EFL_NOLEGACY_API_SUPPORT
#include <Efl_Core.h>
#include "efl_app_suite.h"
#include "../efl_check.h"

EFL_START_TEST(efl_app_test_efl_provider_register)
{
   Efl_Object *t, *n;

   ecore_init();

   t = efl_provider_find(efl_app_main_get(), EFL_LOOP_CLASS);
   fail_if(!efl_isa(t, EFL_LOOP_CLASS));
   fail_if(!efl_isa(t, EFL_APP_CLASS));

   t = efl_provider_find(efl_app_main_get(), EFL_LOOP_TIMER_CLASS);
   fail_if(t != NULL);

   n = efl_add(EFL_LOOP_TIMER_CLASS, efl_app_main_get(),
               efl_loop_timer_interval_set(efl_added, 1.0));
   efl_provider_register(efl_app_main_get(), EFL_LOOP_TIMER_CLASS, n);

   t = efl_provider_find(efl_app_main_get(), EFL_LOOP_TIMER_CLASS);
   fail_if(!efl_isa(t, EFL_LOOP_TIMER_CLASS));
   fail_if(t != n);

   efl_provider_unregister(efl_app_main_get(), EFL_LOOP_TIMER_CLASS, n);

   t = efl_provider_find(efl_app_main_get(), EFL_LOOP_TIMER_CLASS);
   fail_if(t != NULL);

   ecore_shutdown();
}
EFL_END_TEST

static void
efl_app_test_efl_loop_concentric_fail(void *data EINA_UNUSED, const Efl_Event *ev EINA_UNUSED)
{
   ck_abort_msg("test timeout");
}

static void
loop_idle_enter(void *data EINA_UNUSED, const Efl_Event *ev EINA_UNUSED)
{
   static int num = 0;

   if (num++ == 5) efl_loop_quit(efl_main_loop_get(), eina_value_int_init(0));
}

static void
loop_idle(void *data, const Efl_Event *ev EINA_UNUSED)
{
   efl_loop_iterate(data);
}

static void
loop_timer_tick(void *data, const Efl_Event *ev EINA_UNUSED)
{
   efl_loop_iterate(data);
}

EFL_CLASS_SIMPLE_CLASS(efl_loop, "Efl.Loop", EFL_LOOP_CLASS)

EFL_START_TEST(efl_app_test_efl_loop_concentric)
{
   Eo *loop, *loop2, *timer, *timer2;
   int exitcode;

   loop = efl_main_loop_get();
   loop2 = efl_add(efl_loop_realized_class_get(), loop);
   efl_event_callback_add(loop, EFL_LOOP_EVENT_IDLE, loop_idle, loop2);
   efl_event_callback_add(loop, EFL_LOOP_EVENT_IDLE_ENTER, loop_idle_enter, NULL);
   timer = efl_add(EFL_LOOP_TIMER_CLASS, loop2,
     efl_loop_timer_interval_set(efl_added, 0.01),
     efl_event_callback_add(efl_added, EFL_LOOP_TIMER_EVENT_TIMER_TICK, loop_timer_tick, loop)
     );
   timer2 = efl_add(EFL_LOOP_TIMER_CLASS, loop,
     efl_loop_timer_interval_set(efl_added, 0.5),
     efl_event_callback_add(efl_added, EFL_LOOP_TIMER_EVENT_TIMER_TICK, efl_app_test_efl_loop_concentric_fail, NULL)
     );
   exitcode = efl_loop_exit_code_process(efl_loop_begin(loop));
   ck_assert_int_eq(exitcode, 0);
   efl_del(timer2);
   efl_del(timer);
   efl_del(loop2);
}
EFL_END_TEST

EFL_START_TEST(efl_loop_test_realized_name)
{
   ck_assert_str_eq(efl_class_name_get(efl_loop_realized_class_get()), "Efl.Loop_Realized");
}
EFL_END_TEST

#ifndef _WIN32
static void
_signal_usr1_received(void *data EINA_UNUSED, const Efl_Event *ev)
{
   efl_loop_quit(ev->object, eina_value_int_init(0));
}

static void
_signal_usr1_timeout(void *data, const Efl_Event *ev EINA_UNUSED)
{
   efl_loop_quit(data, eina_value_int_init(1));
}

/* ecore_shutdown() blocks the signals ecore handles, so one raised while
   ecore is down stays pending, and the next ecore_init() delivers it the
   moment it unblocks them. */
EFL_START_TEST(efl_app_test_signal_pending_across_shutdown)
{
   Eo *loop, *timer;
   int exitcode;

   ck_assert_int_eq(ecore_shutdown(), 0);
   raise(SIGUSR1);
   ck_assert_int_eq(ecore_init(), 1);

   loop = efl_main_loop_get();
   efl_event_callback_add(loop, EFL_APP_EVENT_SIGNAL_USR1,
                          _signal_usr1_received, NULL);
   timer = efl_add(EFL_LOOP_TIMER_CLASS, loop,
                   efl_loop_timer_interval_set(efl_added, 1.0),
                   efl_event_callback_add(efl_added, EFL_LOOP_TIMER_EVENT_TIMER_TICK,
                                          _signal_usr1_timeout, loop));
   exitcode = efl_loop_exit_code_process(efl_loop_begin(loop));
   efl_del(timer);
   efl_event_callback_del(loop, EFL_APP_EVENT_SIGNAL_USR1,
                          _signal_usr1_received, NULL);
   ck_assert_int_eq(exitcode, 0);
}
EFL_END_TEST
#endif

void efl_app_test_efl_loop(TCase *tc)
{
   tcase_add_test(tc, efl_app_test_efl_provider_register);
   tcase_add_test(tc, efl_app_test_efl_loop_concentric);
   tcase_add_test(tc, efl_loop_test_realized_name);
#ifndef _WIN32
   tcase_add_test(tc, efl_app_test_signal_pending_across_shutdown);
#endif
}
