#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include "ecore_suite.h"

/* Which CRTC an output gets depends on what the kernel reports for its
 * connector and encoders, so the source is built here against a fake
 * libdrm. The atomic and framebuffer hooks are defined by the fb test. */
#include "ecore_drm2_outputs.c"

#define FAKE_CONN_ID 140
#define FAKE_OTHER_CONN_ID 150
#define FAKE_ENC_ID 50
#define FAKE_OTHER_ENC_ID 60
#define FAKE_CONN_CRTC_PROP_ID 7

static uint32_t _fake_crtcs[] = { 85, 91, 97 };
static uint32_t _fake_encoders[] = { FAKE_ENC_ID, FAKE_OTHER_ENC_ID };
static uint32_t _fake_connectors[] = { FAKE_CONN_ID, FAKE_OTHER_CONN_ID };
static uint32_t _fake_conn_encoders[] = { FAKE_ENC_ID };
static drmModeModeInfo _fake_mode = {
   .clock = 148500, .vrefresh = 60,
   .hdisplay = 1920, .hsync_start = 2008, .hsync_end = 2052, .htotal = 2200,
   .vdisplay = 1080, .vsync_start = 1084, .vsync_end = 1089, .vtotal = 1125
};

static drmModeRes _fake_res;
static drmModeConnector _fake_conn;
static drmModeConnector _fake_other_conn;
static drmModeEncoder _fake_enc;
static drmModeEncoder _fake_other_enc;

typedef struct _Fake_Property
{
   uint32_t object_id, property_id;
   uint64_t value;
} Fake_Property;

static Fake_Property _fake_props[16];
static int _fake_props_count = 0;

static drmModeResPtr
_fake_get_resources(int fd EINA_UNUSED)
{
   return &_fake_res;
}

static drmModeConnectorPtr
_fake_get_connector(int fd EINA_UNUSED, uint32_t id)
{
   if (id == FAKE_CONN_ID) return &_fake_conn;
   if (id == FAKE_OTHER_CONN_ID) return &_fake_other_conn;
   return NULL;
}

static drmModeEncoderPtr
_fake_get_encoder(int fd EINA_UNUSED, uint32_t id)
{
   if (id == FAKE_ENC_ID) return &_fake_enc;
   if (id == FAKE_OTHER_ENC_ID) return &_fake_other_enc;
   return NULL;
}

static drmModeCrtcPtr
_fake_get_crtc(int fd EINA_UNUSED, uint32_t id EINA_UNUSED)
{
   return NULL;
}

static void
_fake_free_resources(drmModeResPtr ptr EINA_UNUSED)
{
}

/* What libdrm frees is not there to read any more. */
static void
_fake_free_resources_wiped(drmModeResPtr ptr)
{
   memset(ptr, 0, sizeof(*ptr));
}

static void
_fake_free_connector(drmModeConnectorPtr ptr EINA_UNUSED)
{
}

static void
_fake_free_encoder(drmModeEncoderPtr ptr EINA_UNUSED)
{
}

static int
_fake_create_blob(int fd EINA_UNUSED, const void *data EINA_UNUSED,
                  size_t size EINA_UNUSED, uint32_t *id)
{
   *id = 33;
   return 0;
}

static int
_fake_record_property(drmModeAtomicReqPtr req EINA_UNUSED, uint32_t object_id,
                      uint32_t property_id, uint64_t value)
{
   ck_assert_int_lt(_fake_props_count, EINA_C_ARRAY_LENGTH(_fake_props));
   _fake_props[_fake_props_count].object_id = object_id;
   _fake_props[_fake_props_count].property_id = property_id;
   _fake_props[_fake_props_count].value = value;
   return ++_fake_props_count;
}

static int
_fake_commit(int fd EINA_UNUSED, drmModeAtomicReqPtr req EINA_UNUSED,
             uint32_t flags EINA_UNUSED, void *user_data EINA_UNUSED)
{
   return 0;
}

int (*sym_drmWaitVBlank)(int fd, drmVBlank *vbl) = NULL;
int (*sym_drmHandleEvent)(int fd, drmEventContext *evctx) = NULL;
drmModePropertyPtr (*sym_drmModeGetProperty)(int fd, uint32_t propertyId) = NULL;
void (*sym_drmModeFreeProperty)(drmModePropertyPtr ptr) = NULL;
drmModePropertyBlobPtr (*sym_drmModeGetPropertyBlob)(int fd, uint32_t blob_id) = NULL;
void (*sym_drmModeFreePropertyBlob)(drmModePropertyBlobPtr ptr) = NULL;
int (*sym_drmModeDestroyPropertyBlob)(int fd, uint32_t id) = NULL;
drmModeObjectPropertiesPtr (*sym_drmModeObjectGetProperties)(int fd, uint32_t object_id, uint32_t object_type) = NULL;
void (*sym_drmModeFreeObjectProperties)(drmModeObjectPropertiesPtr ptr) = NULL;
int (*sym_drmModeCreatePropertyBlob)(int fd, const void *data, size_t size, uint32_t *id) = _fake_create_blob;
drmModeEncoderPtr (*sym_drmModeGetEncoder)(int fd, uint32_t encoder_id) = _fake_get_encoder;
void (*sym_drmModeFreeEncoder)(drmModeEncoderPtr ptr) = _fake_free_encoder;
drmModeCrtcPtr (*sym_drmModeGetCrtc)(int fd, uint32_t crtcId) = _fake_get_crtc;
void (*sym_drmModeFreeCrtc)(drmModeCrtcPtr ptr) = NULL;
drmModeResPtr (*sym_drmModeGetResources)(int fd) = _fake_get_resources;
void (*sym_drmModeFreeResources)(drmModeResPtr ptr) = _fake_free_resources;
drmModeConnectorPtr (*sym_drmModeGetConnector)(int fd, uint32_t connectorId) = _fake_get_connector;
void (*sym_drmModeFreeConnector)(drmModeConnectorPtr ptr) = _fake_free_connector;
int (*sym_drmModeConnectorSetProperty)(int fd, uint32_t connector_id, uint32_t property_id, uint64_t value) = NULL;
int (*sym_drmModeCrtcSetGamma)(int fd, uint32_t crtc_id, uint32_t size, uint16_t *red, uint16_t *green, uint16_t *blue) = NULL;

/* One connected connector whose encoder can drive the first two CRTCs,
 * and another encoder that can drive all three. Nothing is lit, and
 * nothing is plugged in the other connector. */
static void
_fake_kms_reset(void)
{
   memset(&_fake_res, 0, sizeof(_fake_res));
   _fake_res.count_crtcs = EINA_C_ARRAY_LENGTH(_fake_crtcs);
   _fake_res.crtcs = _fake_crtcs;
   _fake_res.count_encoders = EINA_C_ARRAY_LENGTH(_fake_encoders);
   _fake_res.encoders = _fake_encoders;
   _fake_res.count_connectors = EINA_C_ARRAY_LENGTH(_fake_connectors);
   _fake_res.connectors = _fake_connectors;

   memset(&_fake_conn, 0, sizeof(_fake_conn));
   _fake_conn.connector_id = FAKE_CONN_ID;
   _fake_conn.connection = DRM_MODE_CONNECTED;
   _fake_conn.count_encoders = EINA_C_ARRAY_LENGTH(_fake_conn_encoders);
   _fake_conn.encoders = _fake_conn_encoders;
   _fake_conn.count_modes = 1;
   _fake_conn.modes = &_fake_mode;

   memset(&_fake_other_conn, 0, sizeof(_fake_other_conn));
   _fake_other_conn.connector_id = FAKE_OTHER_CONN_ID;
   _fake_other_conn.connection = DRM_MODE_DISCONNECTED;

   memset(&_fake_enc, 0, sizeof(_fake_enc));
   _fake_enc.encoder_id = FAKE_ENC_ID;
   _fake_enc.possible_crtcs = 0x3;

   memset(&_fake_other_enc, 0, sizeof(_fake_other_enc));
   _fake_other_enc.encoder_id = FAKE_OTHER_ENC_ID;
   _fake_other_enc.possible_crtcs = 0x7;

   _fake_props_count = 0;
}

EFL_START_TEST(ecore_test_drm2_output_possible_crtc_without_bound_encoder)
{
   Ecore_Drm2_Output output;

   _fake_kms_reset();
   memset(&output, 0, sizeof(output));
   output.conn_id = FAKE_CONN_ID;
   output.crtc_id = _fake_crtcs[0];

   ck_assert(ecore_drm2_output_possible_crtc_get(&output, _fake_crtcs[0]));
   ck_assert(ecore_drm2_output_possible_crtc_get(&output, _fake_crtcs[1]));
   ck_assert(!ecore_drm2_output_possible_crtc_get(&output, _fake_crtcs[2]));
   ck_assert(!ecore_drm2_output_possible_crtc_get(&output, 1234));
}
EFL_END_TEST

EFL_START_TEST(ecore_test_drm2_output_possible_crtc_ignores_other_connectors)
{
   Ecore_Drm2_Output output;

   _fake_kms_reset();
   /* The other encoder drives the third CRTC, which this connector's
    * encoder cannot use. */
   _fake_other_enc.crtc_id = _fake_crtcs[2];
   memset(&output, 0, sizeof(output));
   output.conn_id = FAKE_CONN_ID;
   output.crtc_id = _fake_crtcs[0];

   ck_assert(!ecore_drm2_output_possible_crtc_get(&output, _fake_crtcs[2]));
}
EFL_END_TEST

EFL_START_TEST(ecore_test_drm2_output_atomic_mode_set_binds_connector)
{
   int (*add_property)(drmModeAtomicReqPtr, uint32_t, uint32_t, uint64_t);
   int (*commit)(int, drmModeAtomicReqPtr, uint32_t, void *);
   Ecore_Drm2_Output output;
   Ecore_Drm2_Crtc_State crtc_state;
   Ecore_Drm2_Connector_State conn_state;
   Ecore_Drm2_Output_Mode mode;
   Eina_Bool bound = EINA_FALSE;
   Eina_Bool use_atomic = _ecore_drm2_use_atomic;
   int i;

   _fake_kms_reset();
   memset(&output, 0, sizeof(output));
   memset(&crtc_state, 0, sizeof(crtc_state));
   memset(&conn_state, 0, sizeof(conn_state));
   memset(&mode, 0, sizeof(mode));
   crtc_state.obj_id = _fake_crtcs[1];
   conn_state.obj_id = FAKE_CONN_ID;
   conn_state.crtc.id = FAKE_CONN_CRTC_PROP_ID;
   output.conn_id = FAKE_CONN_ID;
   output.crtc_id = _fake_crtcs[1];
   output.crtc_state = &crtc_state;
   output.conn_state = &conn_state;
   mode.info = _fake_mode;

   add_property = sym_drmModeAtomicAddProperty;
   commit = sym_drmModeAtomicCommit;
   sym_drmModeAtomicAddProperty = _fake_record_property;
   sym_drmModeAtomicCommit = _fake_commit;
   _ecore_drm2_use_atomic = EINA_TRUE;

   ck_assert(ecore_drm2_output_mode_set(&output, &mode, 0, 0));

   sym_drmModeAtomicAddProperty = add_property;
   sym_drmModeAtomicCommit = commit;
   _ecore_drm2_use_atomic = use_atomic;

   for (i = 0; i < _fake_props_count; i++)
     {
        if ((_fake_props[i].object_id == FAKE_CONN_ID) &&
            (_fake_props[i].property_id == FAKE_CONN_CRTC_PROP_ID) &&
            (_fake_props[i].value == _fake_crtcs[1]))
          bound = EINA_TRUE;
     }
   ck_assert(bound);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_drm2_output_crtc_find_keeps_bound_crtc)
{
   Ecore_Drm2_Device dev;

   _fake_kms_reset();
   _fake_enc.crtc_id = _fake_crtcs[1];
   memset(&dev, 0, sizeof(dev));

   ck_assert_int_eq(_output_crtc_find(&dev, &_fake_res, &_fake_conn), 1);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_drm2_output_crtc_find_without_bound_encoder)
{
   Ecore_Drm2_Device dev;

   _fake_kms_reset();
   memset(&dev, 0, sizeof(dev));

   ck_assert_int_eq(_output_crtc_find(&dev, &_fake_res, &_fake_conn), 0);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_drm2_output_crtc_find_skips_taken_crtcs)
{
   Ecore_Drm2_Device dev;
   Ecore_Drm2_Output other;

   _fake_kms_reset();
   _fake_enc.possible_crtcs = 0x7;
   /* The first CRTC belongs to an output already made, the second one is
    * still lit by a connector not made into an output yet. */
   memset(&other, 0, sizeof(other));
   other.crtc_id = _fake_crtcs[0];
   _fake_other_enc.crtc_id = _fake_crtcs[1];
   memset(&dev, 0, sizeof(dev));
   dev.outputs = eina_list_append(NULL, &other);

   ck_assert_int_eq(_output_crtc_find(&dev, &_fake_res, &_fake_conn), 2);

   _fake_enc.possible_crtcs = 0x3;
   ck_assert_int_eq(_output_crtc_find(&dev, &_fake_res, &_fake_conn), -1);

   eina_list_free(dev.outputs);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_drm2_output_modes_without_crtc)
{
   Ecore_Drm2_Device dev;
   Ecore_Drm2_Output output;
   Ecore_Drm2_Output_Mode *mode;

   _fake_kms_reset();
   /* The connector still names its encoder, which drives no CRTC. */
   _fake_conn.encoder_id = FAKE_ENC_ID;
   memset(&dev, 0, sizeof(dev));
   memset(&output, 0, sizeof(output));

   _output_modes_create(&dev, &output, &_fake_conn);

   ck_assert_ptr_nonnull(output.current_mode);
   ck_assert_int_eq(output.current_mode->width, 1920);
   ck_assert_int_eq(output.current_mode->height, 1080);

   EINA_LIST_FREE(output.modes, mode)
     free(mode);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_drm2_outputs_update_follows_connector)
{
   Ecore_Drm2_Device dev;
   Ecore_Drm2_Output output;
   Ecore_Drm2_Output_Mode mode;

   memset(&dev, 0, sizeof(dev));
   memset(&output, 0, sizeof(output));
   memset(&mode, 0, sizeof(mode));
   output.conn_id = FAKE_CONN_ID;
   output.current_mode = &mode;
   output.primary = EINA_TRUE;
   output.connected = EINA_TRUE;
   output.enabled = EINA_TRUE;
   dev.outputs = eina_list_append(NULL, &output);
   sym_drmModeFreeResources = _fake_free_resources_wiped;

   _fake_kms_reset();
   _outputs_update(&dev);
   ck_assert(output.connected);
   ck_assert(output.enabled);

   _fake_kms_reset();
   _fake_conn.connection = DRM_MODE_DISCONNECTED;
   _outputs_update(&dev);
   ck_assert(!output.connected);
   ck_assert(!output.enabled);

   _fake_kms_reset();
   _outputs_update(&dev);
   ck_assert(output.connected);
   ck_assert(output.enabled);

   sym_drmModeFreeResources = _fake_free_resources;
   eina_list_free(dev.outputs);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_drm2_outputs_update_lights_primary_only)
{
   Ecore_Drm2_Device dev;
   Ecore_Drm2_Output primary, other;
   Ecore_Drm2_Output_Mode mode;

   memset(&dev, 0, sizeof(dev));
   memset(&primary, 0, sizeof(primary));
   memset(&other, 0, sizeof(other));
   memset(&mode, 0, sizeof(mode));
   primary.conn_id = FAKE_CONN_ID;
   primary.current_mode = &mode;
   primary.primary = EINA_TRUE;
   primary.connected = EINA_TRUE;
   primary.enabled = EINA_TRUE;
   other.conn_id = FAKE_OTHER_CONN_ID;
   other.current_mode = &mode;
   dev.outputs = eina_list_append(NULL, &primary);
   dev.outputs = eina_list_append(dev.outputs, &other);

   _fake_kms_reset();
   _fake_other_conn.connection = DRM_MODE_CONNECTED;
   _outputs_update(&dev);
   ck_assert(primary.connected);
   ck_assert(primary.enabled);
   ck_assert(!other.connected);
   ck_assert(!other.enabled);

   eina_list_free(dev.outputs);
}
EFL_END_TEST

void
ecore_test_ecore_drm2_outputs(TCase *tc)
{
   tcase_add_test(tc, ecore_test_drm2_output_possible_crtc_without_bound_encoder);
   tcase_add_test(tc, ecore_test_drm2_output_possible_crtc_ignores_other_connectors);
   tcase_add_test(tc, ecore_test_drm2_output_atomic_mode_set_binds_connector);
   tcase_add_test(tc, ecore_test_drm2_output_crtc_find_keeps_bound_crtc);
   tcase_add_test(tc, ecore_test_drm2_output_crtc_find_without_bound_encoder);
   tcase_add_test(tc, ecore_test_drm2_output_crtc_find_skips_taken_crtcs);
   tcase_add_test(tc, ecore_test_drm2_output_modes_without_crtc);
   tcase_add_test(tc, ecore_test_drm2_outputs_update_follows_connector);
   tcase_add_test(tc, ecore_test_drm2_outputs_update_lights_primary_only);
}
