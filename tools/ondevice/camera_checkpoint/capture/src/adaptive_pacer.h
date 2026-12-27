/* GPL-2.0-or-later. AI-assisted source-cadence selector for 30fps rear video.
 * Observe the host callback clock, not sensor exposure time. Never modify PTS. */
#ifndef SKEUSE_ADAPTIVE_PACER_H
#define SKEUSE_ADAPTIVE_PACER_H
#include <stdint.h>
#include <stdbool.h>
typedef struct {
    uint64_t prev_ns, selected_ns, gaps[4];
    unsigned count, fill, head, stride;
} AdaptivePacer;

static inline unsigned adaptive_observe(AdaptivePacer *p,uint64_t now) {
    if(p->prev_ns && now>p->prev_ns){
        uint64_t dt=now-p->prev_ns;
        /* Don't treat stalls as evidence of a stable source cadence. */
        if(dt>60000000ULL){p->fill=0;p->head=0;}
        else{
            p->gaps[p->head]=dt;
            p->head=(p->head+1u)&3u;
            if(p->fill<4)p->fill++;
        }
    }
    p->prev_ns=now;
    if(p->count<100)p->count++;
    p->stride=0;
    if(p->fill==4){
        uint64_t sum=p->gaps[0]+p->gaps[1]+p->gaps[2]+p->gaps[3];
        /* Four callback intervals: classify near 120, 60, or 30 Hz.
         * An average in a gap between bins is intentionally unknown. */
        if(sum>=27000000ULL && sum<=41000000ULL)p->stride=4;
        else if(sum>=55000000ULL && sum<=79000000ULL)p->stride=2;
        else if(sum>=108000000ULL && sum<=157000000ULL)p->stride=1;
    }
    return p->stride;
}
static inline bool adaptive_due(AdaptivePacer *p,uint64_t now) {
    unsigned stride=adaptive_observe(p,now);
    if(!p->selected_ns || now<p->selected_ns)return true;
    uint64_t elapsed=now-p->selected_ns;
    /* 25ms absolute floor. Never try to catch up by emitting one callback
     * immediately following a late selection. The next accepted frame
     * creates a fresh local phase instead of using an old global deadline. */
    if(elapsed<25000000ULL)return false;
    /* Protect against transition/misclassification waiting too many callbacks. */
    if(elapsed>=37500000ULL)return true;
    if(stride)return p->count>=stride;
    /* Unknown input cadence: choose first arrival within practical range. */
    return elapsed>=28000000ULL;
}
static inline void adaptive_selected(AdaptivePacer *p,uint64_t now) {
    p->selected_ns=now;p->count=0;
}
#endif
