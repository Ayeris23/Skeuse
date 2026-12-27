#ifndef SKEUSE_HDR_SETTLE_H
#define SKEUSE_HDR_SETTLE_H
#include "hdr_bracket.h"

typedef struct {
    HDRLumaStats baseline, last;
    unsigned frames, stable;
    int changed;
} HdrSettle;

static unsigned hdr_absdiff(unsigned a,unsigned b) { return a>b?a-b:b-a; }
static unsigned hdr_mean_q8(HDRLumaStats a) {
    /* 19,481 samples; product is bounded below UINT32_MAX. */
    return a.count ? (a.sum*256u)/a.count : 0;
}
static void hdr_settle_begin(HdrSettle *s,HDRLumaStats base,int same_target) {
    s->baseline=s->last=base;
    s->frames=s->stable=0;s->changed=same_target;
}
/* Return 1 if data shows a response and a three-frame plateau, 0 otherwise.
 * Exposure application is inferred from luma, not a hardware exposure timestamp. */
static int hdr_settle_frame(HdrSettle *s,HDRLumaStats a) {
    if(!a.count||a.count!=s->baseline.count)return 0;
    unsigned q=hdr_mean_q8(a);
    unsigned delta=hdr_absdiff(q,hdr_mean_q8(s->baseline));
    if(delta>=384u || hdr_absdiff(a.dark,s->baseline.dark)>=a.count/100u ||
       hdr_absdiff(a.bright,s->baseline.bright)>=a.count/100u ||
       hdr_absdiff(a.clipped,s->baseline.clipped)>=a.count/150u)
        s->changed=1;
    int near=hdr_absdiff(q,hdr_mean_q8(s->last))<=192u &&
        hdr_absdiff(a.dark,s->last.dark)<=a.count/100u &&
        hdr_absdiff(a.bright,s->last.bright)<=a.count/100u &&
        hdr_absdiff(a.clipped,s->last.clipped)<=a.count/150u;
    s->stable=(s->changed && near)?s->stable+1:0;
    s->frames++;s->last=a;
    return s->frames>=4 && s->stable>=3 && s->changed;
}
#endif
