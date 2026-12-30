/* SPDX-License-Identifier: GPL-2.0-or-later
 * Exact per-frame A9 firmware gains. AI-assisted mapping verified against
 * the supplied stock H6ISP metadata writer (arm64): AE +4 -> AGC,
 * +8 -> sensorDGain, +6 -> ispDGain, zero-extended integers (Q8).
 * No ISO proxy or calibration constants. Passed by value, never cached.
 */
#ifndef SKEUSE_NATIVE_HDR_GAIN_VALUES_H
#define SKEUSE_NATIVE_HDR_GAIN_VALUES_H
typedef struct { uint16_t agc, sensor, isp; } HdrGains;
static inline HdrGains hdr_gains_from_ae(uint16_t a,uint16_t b,uint16_t c) {
    return (HdrGains){a,c,b};
}
static inline bool hdr_gains_valid(HdrGains g) {
    return g.agc && g.sensor && g.isp &&
        g.agc!=0xa5a5 && g.sensor!=0xa5a5 && g.isp!=0xa5a5;
}
#endif
