/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef SKEUSE_UNPACED_SWITCH_GATE_H
#define SKEUSE_UNPACED_SWITCH_GATE_H
#include <stdbool.h>
#define UNPACED_SWITCH_ARM "/private/var/tmp/skeuse_camera_unpaced_switch_v1"
static inline bool unpaced_switch_gate(bool cfg3_selected, bool paced_30fps_nv12,
                                      bool armed, bool v4_fast) {
    return cfg3_selected && paced_30fps_nv12 && armed && v4_fast;
}
#endif
