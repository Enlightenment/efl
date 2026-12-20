#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include "elput_private.h"
#include "elput_suite.h"

/* No device is on this seat: libinput starts without opening any */
#define TEST_SEAT "seat-elput-test"

static Elput_Manager *
_test_manager_input_init(void)
{
   Elput_Manager *em;

   em = calloc(1, sizeof(Elput_Manager));
   ck_assert_ptr_nonnull(em);
   em->seat = TEST_SEAT;
   ck_assert(elput_input_init(em));
   return em;
}

static void
_test_manager_input_init_wait(Elput_Manager *em)
{
   while (em->input.thread)
     ecore_main_loop_iterate_may_block(EINA_TRUE);
}

static void
_test_manager_free(Elput_Manager *em)
{
   elput_input_shutdown(em);
   free(em);
}

EFL_START_TEST(elput_test_input_enable_during_init)
{
   Elput_Manager *em;

   em = _test_manager_input_init();
   _elput_input_enable(em);
   _test_manager_input_init_wait(em);
   ck_assert_ptr_nonnull(em->input.lib);
   ck_assert_ptr_nonnull(em->input.hdlr);
   ck_assert(!em->input.suspended);
   _test_manager_free(em);
}
EFL_END_TEST

EFL_START_TEST(elput_test_input_disable_during_init)
{
   Elput_Manager *em;

   em = _test_manager_input_init();
   _elput_input_disable(em);
   _test_manager_input_init_wait(em);
   ck_assert_ptr_nonnull(em->input.lib);
   ck_assert_ptr_nonnull(em->input.hdlr);
   ck_assert(em->input.suspended);
   _elput_input_enable(em);
   ck_assert(!em->input.suspended);
   _test_manager_free(em);
}
EFL_END_TEST

void
elput_test_input(TCase *tc)
{
   tcase_add_test(tc, elput_test_input_enable_during_init);
   tcase_add_test(tc, elput_test_input_disable_during_init);
}
