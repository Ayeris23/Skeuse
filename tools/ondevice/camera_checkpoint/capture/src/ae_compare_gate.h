/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef SKEUSE_AE_COMPARE_GATE_H
#define SKEUSE_AE_COMPARE_GATE_H
#include <stdbool.h>
#define AE_COMPARE_ARM "/private/var/tmp/skeuse_ae_compare_v1"
#define AE_NATIVE_ARM "/private/var/tmp/skeuse_ae_native_v1"
static inline bool ae_compare_native_gate(bool full_range_rear_photo,
                                          bool compare, bool native, bool hdr_off) {
    return full_range_rear_photo && compare && native && hdr_off;
}
#endif
