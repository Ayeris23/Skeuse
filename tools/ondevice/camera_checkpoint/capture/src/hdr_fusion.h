/* SkeuSE portable full-range NV12 exposure fusion, GPL-2.0-or-later.
 * Static-scene diagnostic, not a calibrated radiance-map reconstruction.
 * Pixel planes must be valid, independently allocated and already aligned.
 * Input order low, middle, high; output is separate from ALL inputs. */
#ifndef SKEUSE_HDR_FUSION_H
#define SKEUSE_HDR_FUSION_H
#include <stdint.h>
#include <stddef.h>
typedef struct {
    const uint8_t *y, *uv;
    size_t y_stride, uv_stride;
} HdrInput;
typedef struct {
    uint8_t *y, *uv;
    size_t y_stride, uv_stride;
} HdrOutput;
typedef struct {
    uint32_t low_majority, high_majority, middle_only, motion_rejected;
    unsigned low_alignment, high_alignment; /* squared correlation, per mille */
    int low_dx, low_dy, high_dx, high_dy;
} HdrStats;
/* 0 = fused; 1 = copied middle because alignment is uncertain; -1 = invalid/error.
 * No OpenGL, no extra full-size allocations; 256 KiB transient LUT (64 KiB histogram freed first). */
int hdr_fuse_nv12(const HdrInput frames[3], HdrOutput out,
                  unsigned width, unsigned height, HdrStats *stats);
#endif
