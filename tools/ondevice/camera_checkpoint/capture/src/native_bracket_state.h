/* GPL-2.0-or-later. Native HDR bracket sequencing, independently testable.
 * The requested EV and ISP target are intentionally distinct: the H6 0x0204
 * value is an AE target, not a calibrated sensor exposure. */
#ifndef SKEUSE_NATIVE_BRACKET_STATE_H
#define SKEUSE_NATIVE_BRACKET_STATE_H
#include "hdr_settle.h"
#define NB_ARM "/Library/SkeuSECameraRecovery-v1/flags/skeuse_nativehdr_bracket_enabled"
#define NB_MIN_MS 350u
#define NB_MIN_FRAMES 10u
#define NB_STEP_TIMEOUT_MS 1800u
#define NB_TOTAL_TIMEOUT_MS 7000u
typedef struct {
    unsigned active,step,saved,targets[4],serial,frames,stable;
    unsigned measured,publish_failures;
    uint64_t started_ns,command_ns;
    HDRLumaStats baseline,last,selected;
} NativeBracket;
static int nb_target_plan(unsigned base,unsigned out[4]) {
    /* Limit to values in the previously tested 32..256 range. The middle
     * and reference terms preserve the actual automatic AE target. */
    if(base<64 || base>158)return 0;
    out[0]=base;out[1]=base*4u>256u?256u:base*4u;
    out[2]=base;out[3]=base/4u<32u?32u:base/4u;
    return 1;
}
static int nb_ev(unsigned step){return step==1?2:step==3?-2:0;}
static void nb_settle_begin(NativeBracket *b,HDRLumaStats from,uint64_t now) {
    b->baseline=b->last=from;b->frames=b->stable=0;b->command_ns=now;
}
/* A latency floor plus directionally distinct and locally stable luma.
 * Not a proof of the sensor's physical exposure time, nor motion detection.
 * Require the post-command response to remain distinct through the plateau. */
static int nb_settle_sample(NativeBracket *b,HDRLumaStats a,unsigned age_ms) {
    if(!a.count||a.count!=b->baseline.count)return 0;
    unsigned q=hdr_mean_q8(a),base=hdr_mean_q8(b->baseline);
    unsigned delta=base/30u;if(delta<384u)delta=384u;
    int direction=b->targets[b->step]>b->targets[b->step-1];
    int moved=direction?(q>base&&q-base>=delta):(base>q&&base-q>=delta);
    int near=hdr_absdiff(q,hdr_mean_q8(b->last))<=192u &&
        hdr_absdiff(a.dark,b->last.dark)<=a.count/100u &&
        hdr_absdiff(a.bright,b->last.bright)<=a.count/100u &&
        hdr_absdiff(a.clipped,b->last.clipped)<=a.count/150u;
    ++b->frames;
    /* Do not accumulate plateau samples during the command latency floor. */
    b->stable=(age_ms>=NB_MIN_MS&&b->frames>=NB_MIN_FRAMES&&moved&&near)?b->stable+1:0;
    b->last=a;
    return b->stable>=4;
}
#endif
