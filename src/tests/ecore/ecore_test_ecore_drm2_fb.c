#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include "ecore_suite.h"

/* The flip state machine is driven by kernel events that no test machine can
 * be asked to delay, so its source is built here against a fake libdrm. */
#include "ecore_drm2_fb.c"

int _ecore_drm2_log_dom = -1;
Eina_Bool _ecore_drm2_use_atomic = EINA_TRUE;

static int _commit_attempts = 0;
static int _commits_accepted = 0;
static int _commit_result = 0;
static int _test_commit_result = 0;
static char _fake_atomic_req;
static uint32_t _conn_crtc_object_id = 0;
static uint32_t _conn_crtc_property_id = 0;
static uint64_t _conn_crtc_requested = 0;

static int
_fake_atomic_commit(int fd EINA_UNUSED, drmModeAtomicReqPtr req EINA_UNUSED, uint32_t flags,
                    void *user_data EINA_UNUSED)
{
   if (flags & DRM_MODE_ATOMIC_TEST_ONLY) return _test_commit_result;

   _commit_attempts++;
   if (_commit_result) return _commit_result;
   _commits_accepted++;
   return 0;
}

static drmModeAtomicReqPtr
_fake_atomic_alloc(void)
{
   return (drmModeAtomicReqPtr)&_fake_atomic_req;
}

static void
_fake_atomic_free(drmModeAtomicReqPtr req EINA_UNUSED)
{
}

static int
_fake_atomic_add_property(drmModeAtomicReqPtr req EINA_UNUSED, uint32_t object_id,
                          uint32_t property_id, uint64_t value)
{
   if ((object_id == _conn_crtc_object_id) &&
       (property_id == _conn_crtc_property_id))
     _conn_crtc_requested = value;
   return 1;
}

static void
_fake_atomic_set_cursor(drmModeAtomicReqPtr req EINA_UNUSED, int cursor EINA_UNUSED)
{
}

static int
_fake_rm_fb(int fd EINA_UNUSED, uint32_t id EINA_UNUSED)
{
   return 0;
}

int (*sym_drmIoctl)(int fd, unsigned long request, void *arg) = NULL;
drmModeAtomicReqPtr (*sym_drmModeAtomicAlloc)(void) = _fake_atomic_alloc;
void (*sym_drmModeAtomicFree)(drmModeAtomicReqPtr req) = _fake_atomic_free;
int (*sym_drmModeAtomicAddProperty)(drmModeAtomicReqPtr req, uint32_t object_id, uint32_t property_id, uint64_t value) = _fake_atomic_add_property;
int (*sym_drmModeAtomicCommit)(int fd, drmModeAtomicReqPtr req, uint32_t flags, void *user_data) = _fake_atomic_commit;
void (*sym_drmModeAtomicSetCursor)(drmModeAtomicReqPtr req, int cursor) = _fake_atomic_set_cursor;
int (*sym_drmModeSetCrtc)(int fd, uint32_t crtcId, uint32_t bufferId, uint32_t x, uint32_t y, uint32_t *connectors, int count, drmModeModeInfoPtr mode) = NULL;
int (*sym_drmModeAddFB)(int fd, uint32_t width, uint32_t height, uint8_t depth, uint8_t bpp, uint32_t pitch, uint32_t bo_handle, uint32_t *buf_id) = NULL;
int (*sym_drmModeAddFB2)(int fd, uint32_t width, uint32_t height, uint32_t pixel_format, uint32_t bo_handles[4], uint32_t pitches[4], uint32_t offsets[4], uint32_t *buf_id, uint32_t flags) = NULL;
int (*sym_drmModeRmFB)(int fd, uint32_t bufferId) = _fake_rm_fb;
int (*sym_drmModePageFlip)(int fd, uint32_t crtc_id, uint32_t fb_id, uint32_t flags, void *user_data) = NULL;
int (*sym_drmModeDirtyFB)(int fd, uint32_t bufferId, drmModeClipPtr clips, uint32_t num_clips) = NULL;
int (*sym_drmPrimeFDToHandle)(int fd, int prime_fd, uint32_t *handle) = NULL;

typedef struct _Flip_Fixture
{
   Ecore_Drm2_Output output;
   Ecore_Drm2_Crtc_State crtc;
   Ecore_Drm2_Output_Mode mode;
   Ecore_Drm2_Fb *fb;
   int event_fds[2];
} Flip_Fixture;

/* Leaves one accepted flip of f->fb waiting for its event. */
static void
_flip_fixture_init(Flip_Fixture *f)
{
   ecore_init();
   _ecore_drm2_log_dom = EINA_LOG_DOMAIN_GLOBAL;
   _commit_attempts = 0;
   _commits_accepted = 0;
   _commit_result = 0;
   _test_commit_result = 0;

   memset(f, 0, sizeof(Flip_Fixture));
   ck_assert_int_eq(pipe(f->event_fds), 0);
   f->output.fd = f->event_fds[0];
   f->output.enabled = EINA_TRUE;
   f->output.current_mode = &f->mode;
   f->output.crtc_state = &f->crtc;

   f->fb = calloc(1, sizeof(Ecore_Drm2_Fb));
   ck_assert_ptr_nonnull(f->fb);
   f->fb->ref = 1;
   f->fb->gbm = EINA_TRUE;

   ck_assert_int_eq(ecore_drm2_fb_flip(f->fb, &f->output), 0);
   ck_assert_ptr_eq(f->output.pending.fb, f->fb);
   ck_assert_int_eq(_commits_accepted, 1);
}

static void
_flip_fixture_shutdown(Flip_Fixture *f)
{
   if (f->output.flip_timeout) ecore_timer_del(f->output.flip_timeout);
   if (f->output.pending.fb)
     _ecore_drm2_fb_buffer_release(&f->output, &f->output.pending);
   if (f->output.current.fb)
     _ecore_drm2_fb_buffer_release(&f->output, &f->output.current);
   ecore_drm2_fb_discard(f->fb);
   close(f->event_fds[0]);
   close(f->event_fds[1]);
   ecore_shutdown();
}

static void
_flip_timeout_fire(Flip_Fixture *f)
{
   if (f->output.flip_timeout) ecore_timer_del(f->output.flip_timeout);
   _cb_flip_timeout(&f->output);
}

static int
_fake_page_flip_busy(int fd EINA_UNUSED, uint32_t crtc_id EINA_UNUSED,
                     uint32_t fb_id EINA_UNUSED, uint32_t flags EINA_UNUSED,
                     void *data EINA_UNUSED)
{
   errno = EBUSY;
   return -1;
}

static void
_fake_page_flip_log(const Eina_Log_Domain *domain EINA_UNUSED,
                    Eina_Log_Level level EINA_UNUSED, const char *file EINA_UNUSED,
                    const char *fn EINA_UNUSED, int line EINA_UNUSED,
                    const char *fmt EINA_UNUSED, void *data EINA_UNUSED,
                    va_list args EINA_UNUSED)
{
   errno = EBUSY;
}

EFL_START_TEST(ecore_test_drm2_fb_legacy_busy_does_not_mark_pending)
{
   Flip_Fixture f;
   int ret;

   _flip_fixture_init(&f);
   ecore_drm2_fb_flip_complete(&f.output);
   _ecore_drm2_use_atomic = EINA_FALSE;
   sym_drmModePageFlip = _fake_page_flip_busy;

   eina_log_print_cb_set(_fake_page_flip_log, NULL);
   ret = ecore_drm2_fb_flip(NULL, &f.output);
   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);

   sym_drmModePageFlip = NULL;
   _ecore_drm2_use_atomic = EINA_TRUE;
   ck_assert_int_eq(ret, -1);
   ck_assert_ptr_null(f.output.pending.fb);
   ck_assert_ptr_null(f.output.next.fb);
   ck_assert_ptr_eq(f.output.current.fb, f.fb);
   ck_assert_int_eq(f.fb->ref, 2);
   _flip_fixture_shutdown(&f);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_drm2_fb_extra_flip_event_keeps_current)
{
   Flip_Fixture f;

   _flip_fixture_init(&f);

   ecore_drm2_fb_flip_complete(&f.output);
   ecore_drm2_fb_flip_complete(&f.output);
   ck_assert_ptr_eq(f.output.current.fb, f.fb);

   ck_assert_int_eq(ecore_drm2_fb_flip(NULL, &f.output), 0);
   ck_assert_int_eq(_commits_accepted, 2);
   ecore_drm2_fb_flip_complete(&f.output);

   _flip_fixture_shutdown(&f);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_drm2_fb_repeated_flip_releases_buffer)
{
   Flip_Fixture f;
   Ecore_Drm2_Fb *replacement;

   _flip_fixture_init(&f);
   ecore_drm2_fb_flip_complete(&f.output);

   ck_assert_int_eq(ecore_drm2_fb_flip(f.fb, &f.output), 0);
   ecore_drm2_fb_flip_complete(&f.output);
   ck_assert_int_eq(ecore_drm2_fb_flip(NULL, &f.output), 0);
   ecore_drm2_fb_flip_complete(&f.output);

   replacement = calloc(1, sizeof(Ecore_Drm2_Fb));
   ck_assert_ptr_nonnull(replacement);
   replacement->ref = 1;
   replacement->gbm = EINA_TRUE;
   ck_assert_int_eq(ecore_drm2_fb_flip(replacement, &f.output), 0);
   ecore_drm2_fb_flip_complete(&f.output);

   ck_assert_int_eq(ecore_drm2_fb_busy_get(f.fb), EINA_FALSE);
   _flip_fixture_shutdown(&f);
   ecore_drm2_fb_discard(replacement);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_drm2_fb_tick_preserves_queued_frame)
{
   Flip_Fixture f;
   Ecore_Drm2_Fb *queued;

   _flip_fixture_init(&f);
   queued = calloc(1, sizeof(Ecore_Drm2_Fb));
   ck_assert_ptr_nonnull(queued);
   queued->ref = 1;
   queued->gbm = EINA_TRUE;

   ck_assert_int_eq(ecore_drm2_fb_flip(queued, &f.output), 0);
   ck_assert_int_eq(ecore_drm2_fb_flip(NULL, &f.output), 0);
   ck_assert_int_eq(_commits_accepted, 1);
   ck_assert(ecore_drm2_fb_flip_complete(&f.output));
   ck_assert_int_eq(ecore_drm2_fb_flip(NULL, &f.output), 0);
   ck_assert_ptr_eq(f.output.pending.fb, queued);
   ck_assert_int_eq(_commits_accepted, 2);

   _flip_fixture_shutdown(&f);
   ck_assert(!ecore_drm2_fb_busy_get(queued));
   ecore_drm2_fb_discard(queued);
}
EFL_END_TEST

static void
_count_release(Ecore_Drm2_Fb *fb EINA_UNUSED, Ecore_Drm2_Fb_Status status, void *data)
{
   int *releases = data;

   if (status == ECORE_DRM2_FB_STATUS_RELEASE) (*releases)++;
}

EFL_START_TEST(ecore_test_drm2_fb_drop_duplicate_queued_frame)
{
   Flip_Fixture f;
   int releases = 0;

   _flip_fixture_init(&f);
   f.fb->status_handler = _count_release;
   f.fb->status_data = &releases;

   ck_assert_int_eq(ecore_drm2_fb_flip(f.fb, &f.output), 0);
   ck_assert(ecore_drm2_fb_release(&f.output, EINA_FALSE));
   ck_assert_int_eq(releases, 0);

   ecore_drm2_fb_flip_complete(&f.output);
   ck_assert(ecore_drm2_fb_release(&f.output, EINA_TRUE));
   ck_assert_int_eq(releases, 1);
   _flip_fixture_shutdown(&f);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_drm2_fb_timeout_waits_while_busy)
{
   Flip_Fixture f;

   _flip_fixture_init(&f);

   _test_commit_result = -EBUSY;
   _commit_result = -EBUSY;
   _flip_timeout_fire(&f);
   ck_assert_int_eq(_commit_attempts, 2);
   ck_assert_int_eq(_commits_accepted, 1);
   ck_assert_ptr_nonnull(f.output.flip_timeout);
   ck_assert_ptr_eq(f.output.pending.fb, f.fb);

   _flip_fixture_shutdown(&f);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_drm2_fb_timeout_leaves_queued_event)
{
   Flip_Fixture f;

   _flip_fixture_init(&f);

   ck_assert_int_eq(write(f.event_fds[1], "e", 1), 1);
   _flip_timeout_fire(&f);
   ck_assert_int_eq(_commit_attempts, 1);
   ck_assert_ptr_nonnull(f.output.flip_timeout);

   _flip_fixture_shutdown(&f);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_drm2_fb_timeout_recovers_lost_event)
{
   Flip_Fixture f;

   _flip_fixture_init(&f);

   _flip_timeout_fire(&f);
   ck_assert_int_eq(_commits_accepted, 2);
   ck_assert_ptr_nonnull(f.output.flip_timeout);

   _flip_fixture_shutdown(&f);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_drm2_fb_timeout_after_completion_is_ignored)
{
   Flip_Fixture f;

   _flip_fixture_init(&f);

   ecore_drm2_fb_flip_complete(&f.output);
   _cb_flip_timeout(&f.output);
   ck_assert_int_eq(_commit_attempts, 1);

   _flip_fixture_shutdown(&f);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_drm2_fb_flip_binds_connector_of_active_crtc)
{
   Ecore_Drm2_Output output;
   Ecore_Drm2_Crtc_State crtc_state;
   Ecore_Drm2_Connector_State conn_state;
   Ecore_Drm2_Output_Mode mode;
   Ecore_Drm2_Fb *fb;
   int event_fds[2];

   ecore_init();
   _ecore_drm2_log_dom = EINA_LOG_DOMAIN_GLOBAL;
   _commits_accepted = 0;
   _commit_result = 0;
   _test_commit_result = 0;
   ck_assert_int_eq(pipe(event_fds), 0);

   /* A mode set the kernel refused, as amdgpu refuses to light a CRTC
    * without its primary plane, leaves the connector detached: the CRTC
    * is active in this state, not in the kernel's. */
   memset(&output, 0, sizeof(output));
   memset(&crtc_state, 0, sizeof(crtc_state));
   memset(&conn_state, 0, sizeof(conn_state));
   memset(&mode, 0, sizeof(mode));
   crtc_state.obj_id = 85;
   crtc_state.active.value = 1;
   conn_state.obj_id = 140;
   conn_state.crtc.id = 7;
   output.fd = event_fds[0];
   output.enabled = EINA_TRUE;
   output.crtc_id = 85;
   output.current_mode = &mode;
   output.crtc_state = &crtc_state;
   output.conn_state = &conn_state;
   _conn_crtc_object_id = conn_state.obj_id;
   _conn_crtc_property_id = conn_state.crtc.id;
   _conn_crtc_requested = 0;

   fb = calloc(1, sizeof(Ecore_Drm2_Fb));
   ck_assert_ptr_nonnull(fb);
   fb->ref = 1;
   fb->gbm = EINA_TRUE;

   ck_assert_int_eq(ecore_drm2_fb_flip(fb, &output), 0);
   ck_assert_int_eq(_commits_accepted, 1);
   ck_assert_int_eq(_conn_crtc_requested, output.crtc_id);

   _conn_crtc_object_id = 0;
   _conn_crtc_property_id = 0;
   if (output.flip_timeout) ecore_timer_del(output.flip_timeout);
   _ecore_drm2_fb_buffer_release(&output, &output.pending);
   ecore_drm2_fb_discard(fb);
   close(event_fds[0]);
   close(event_fds[1]);
   ecore_shutdown();
}
EFL_END_TEST

void
ecore_test_ecore_drm2_fb(TCase *tc)
{
   tcase_add_test(tc, ecore_test_drm2_fb_legacy_busy_does_not_mark_pending);
   tcase_add_test(tc, ecore_test_drm2_fb_extra_flip_event_keeps_current);
   tcase_add_test(tc, ecore_test_drm2_fb_repeated_flip_releases_buffer);
   tcase_add_test(tc, ecore_test_drm2_fb_tick_preserves_queued_frame);
   tcase_add_test(tc, ecore_test_drm2_fb_drop_duplicate_queued_frame);
   tcase_add_test(tc, ecore_test_drm2_fb_timeout_waits_while_busy);
   tcase_add_test(tc, ecore_test_drm2_fb_timeout_leaves_queued_event);
   tcase_add_test(tc, ecore_test_drm2_fb_timeout_recovers_lost_event);
   tcase_add_test(tc, ecore_test_drm2_fb_timeout_after_completion_is_ignored);
   tcase_add_test(tc, ecore_test_drm2_fb_flip_binds_connector_of_active_crtc);
}
