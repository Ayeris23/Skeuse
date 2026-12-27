#ifndef SKEUSE_HDR_CAMERA_STATE_H
#define SKEUSE_HDR_CAMERA_STATE_H
#include "hdr_settle.h"
#include "hdr_fusion.h"

#define HDR_W 4032u
#define HDR_H 3024u
#define HDR_Y_BYTES (HDR_W*HDR_H)
#define HDR_NV_BYTES (HDR_Y_BYTES+HDR_Y_BYTES/2u)
#define HDR_REQ "/private/var/tmp/skeuse_hdr_camera_request"
#define HDR_STATUS "/private/var/tmp/skeuse_hdr_camera_status"
#define HDR_ELIGIBLE "/private/var/tmp/skeuse_hdr_camera_eligible"
#define HDR_ARM_FLAG "/private/var/tmp/skeuse_hdr_camera_armed"
typedef struct {
    unsigned token, last_token, saved, target, step, mode, holding, published, fused_fallback;
    uint64_t started_ns, command_ns, hold_ns, ready_ns;
    HdrSettle settle;
    uint8_t *low, *middle, *fused;
} HdrCamera;
#endif
