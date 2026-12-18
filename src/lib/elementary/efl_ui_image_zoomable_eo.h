#include "efl_ui_image_zoomable_pan.eo.h"
#include "efl_ui_image_zoomable.eo.h"

/* The download events were declared here until Efl.Ui.Image took them over,
 * and the macros keep naming them. They now stand for the descriptors of
 * Efl.Ui.Image, which Efl.Ui.Image_Zoomable emits.
 *
 * Binaries built before the move registered on the four descriptors below,
 * which stay exported, and Efl.Ui.Image_Zoomable emits those as well.
 */
EAPI EAPI_WEAK extern const Efl_Event_Description _EFL_UI_IMAGE_ZOOMABLE_EVENT_DOWNLOAD_START;
EAPI EAPI_WEAK extern const Efl_Event_Description _EFL_UI_IMAGE_ZOOMABLE_EVENT_DOWNLOAD_PROGRESS;
EAPI EAPI_WEAK extern const Efl_Event_Description _EFL_UI_IMAGE_ZOOMABLE_EVENT_DOWNLOAD_DONE;
EAPI EAPI_WEAK extern const Efl_Event_Description _EFL_UI_IMAGE_ZOOMABLE_EVENT_DOWNLOAD_ERROR;

#define EFL_UI_IMAGE_ZOOMABLE_EVENT_DOWNLOAD_START EFL_UI_IMAGE_EVENT_DOWNLOAD_START
#define EFL_UI_IMAGE_ZOOMABLE_EVENT_DOWNLOAD_PROGRESS EFL_UI_IMAGE_EVENT_DOWNLOAD_PROGRESS
#define EFL_UI_IMAGE_ZOOMABLE_EVENT_DOWNLOAD_DONE EFL_UI_IMAGE_EVENT_DOWNLOAD_DONE
#define EFL_UI_IMAGE_ZOOMABLE_EVENT_DOWNLOAD_ERROR EFL_UI_IMAGE_EVENT_DOWNLOAD_ERROR
