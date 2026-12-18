#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <fcntl.h>
#include <unistd.h>

#include <Eina.h>
#include <Ecore.h>

#include "elput_async_open.h"
#include "elput_suite.h"

#define TEST_REQUESTS_MAX 2

typedef struct _Test_Opens Test_Opens;

typedef void (*Test_Request_Cb)(Test_Opens *to, Ecore_Thread *thread, Elput_Async_Open *ao);

struct _Test_Opens
{
   Test_Request_Cb request_cb;
   Elput_Async_Open *unanswered[TEST_REQUESTS_MAX];
   double timeout;
   int fds[TEST_REQUESTS_MAX];
   int results[TEST_REQUESTS_MAX];
   int requests;
   int received;
   Eina_Bool late_reply_taken : 1;
};

static void
_test_thread_run(void *data, Ecore_Thread *thread)
{
   Test_Opens *to = data;
   int i;

   for (i = 0; i < to->requests; i++)
     to->results[i] =
       _elput_async_open_request(thread, NULL, "/dev/null", O_RDWR, to->timeout);
}

static void
_test_thread_notify(void *data, Ecore_Thread *thread, void *msg)
{
   Test_Opens *to = data;

   to->request_cb(to, thread, msg);
   to->received++;
}

static void
_test_thread_done(void *data EINA_UNUSED, Ecore_Thread *thread EINA_UNUSED)
{
   ecore_main_loop_quit();
}

static void
_test_opens_run(Test_Opens *to, int requests, double timeout)
{
   int p[2];

   ck_assert_int_eq(pipe(p), 0);
   to->fds[0] = p[0];
   to->fds[1] = p[1];
   to->requests = requests;
   to->timeout = timeout;
   ck_assert_ptr_nonnull(ecore_thread_feedback_run(_test_thread_run,
                                                   _test_thread_notify,
                                                   _test_thread_done,
                                                   _test_thread_done,
                                                   to, EINA_TRUE));
   ecore_main_loop_begin();
}

static void
_test_opens_cleanup(Test_Opens *to)
{
   close(to->fds[0]);
   close(to->fds[1]);
}

static void
_request_answer(Test_Opens *to, Ecore_Thread *thread EINA_UNUSED, Elput_Async_Open *ao)
{
   ck_assert(_elput_async_open_reply(ao, to->fds[to->received]));
}

static void
_request_ignore(Test_Opens *to, Ecore_Thread *thread EINA_UNUSED, Elput_Async_Open *ao)
{
   to->unanswered[to->received] = ao;
}

static void
_request_ignore_first_then_answer_late(Test_Opens *to, Ecore_Thread *thread, Elput_Async_Open *ao)
{
   if (to->received == 0)
     {
        _request_ignore(to, thread, ao);
        return;
     }
   to->late_reply_taken = _elput_async_open_reply(to->unanswered[0], to->fds[0]);
   to->unanswered[0] = NULL;
   _request_answer(to, thread, ao);
}

static void
_request_cancel(Test_Opens *to, Ecore_Thread *thread, Elput_Async_Open *ao)
{
   _request_ignore(to, thread, ao);
   ecore_thread_cancel(thread);
}

EFL_START_TEST(elput_test_async_open_reply)
{
   Test_Opens to = { .request_cb = _request_answer };

   _test_opens_run(&to, 2, 30.0);
   ck_assert_int_eq(to.received, 2);
   ck_assert_int_eq(to.results[0], to.fds[0]);
   ck_assert_int_eq(to.results[1], to.fds[1]);
   _test_opens_cleanup(&to);
}
EFL_END_TEST

EFL_START_TEST(elput_test_async_open_no_reply_times_out)
{
   Test_Opens to = { .request_cb = _request_ignore };

   _test_opens_run(&to, 2, 0.2);
   ck_assert_int_eq(to.received, 2);
   ck_assert_int_eq(to.results[0], -1);
   ck_assert_int_eq(to.results[1], -1);
   ck_assert(!_elput_async_open_reply(to.unanswered[0], to.fds[0]));
   ck_assert(!_elput_async_open_reply(to.unanswered[1], to.fds[1]));
   _test_opens_cleanup(&to);
}
EFL_END_TEST

EFL_START_TEST(elput_test_async_open_late_reply_goes_nowhere)
{
   Test_Opens to = { .request_cb = _request_ignore_first_then_answer_late };

   _test_opens_run(&to, 2, 0.2);
   ck_assert_int_eq(to.received, 2);
   ck_assert_int_eq(to.results[0], -1);
   ck_assert(!to.late_reply_taken);
   ck_assert_int_eq(to.results[1], to.fds[1]);
   _test_opens_cleanup(&to);
}
EFL_END_TEST

EFL_START_TEST(elput_test_async_open_cancel)
{
   Test_Opens to = { .request_cb = _request_cancel };

   _test_opens_run(&to, 1, 30.0);
   ck_assert_int_eq(to.received, 1);
   ck_assert_int_eq(to.results[0], -1);
   ck_assert(!_elput_async_open_reply(to.unanswered[0], to.fds[0]));
   _test_opens_cleanup(&to);
}
EFL_END_TEST

void
elput_test_async_open(TCase *tc)
{
   tcase_add_test(tc, elput_test_async_open_reply);
   tcase_add_test(tc, elput_test_async_open_no_reply_times_out);
   tcase_add_test(tc, elput_test_async_open_late_reply_goes_nowhere);
   tcase_add_test(tc, elput_test_async_open_cancel);
}
