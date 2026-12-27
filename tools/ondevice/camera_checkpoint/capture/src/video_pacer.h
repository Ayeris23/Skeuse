/* GPL-2.0-or-later. AI-assisted phase-tolerant 30 fps selection trial.
 * Select around the target rather than exclusively after it. No timestamp
 * fabrication, queuing, repeated frames, or sleeping in the ISP callback. */
#ifndef SKEUSE_VIDEO_PACER_H
#define SKEUSE_VIDEO_PACER_H
#include <stdint.h>
#include <stdbool.h>
static inline bool video_pacer_due(uint64_t now, uint64_t next, uint64_t last, uint64_t period) {
    if (!period || !next) return true;
    uint64_t slack = period >> 2;
    if (slack > 8000000ULL) slack = 8000000ULL; /* 8 ms at 30 fps */
    /* Avoid catch-up bursts; this still permits true sensor cadence variation. */
    if (last && now >= last && now - last < (period >> 1)) return false;
    return now >= next || next - now <= slack;
}
static inline uint64_t video_pacer_next(uint64_t now, uint64_t next, uint64_t period) {
    /* A substantially late arrival is a real timing discontinuity: rephase
     * instead of trying to deliver a backlog of overdue frames. */
    if (!next || (now >= next && now - next >= (period >> 1))) return now + period;
    return next + period;
}
#endif
