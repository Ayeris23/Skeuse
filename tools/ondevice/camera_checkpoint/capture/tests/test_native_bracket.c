#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/native_bracket_state.h"
static HDRLumaStats sample(unsigned mean_q8,unsigned dark) {
    HDRLumaStats s={19481,(19481*mean_q8)/256u,dark,75,40};
    return s;
}
int main(void) {
    NativeBracket b={0};
    unsigned t[4];assert(nb_target_plan(64,t));
    assert(t[0]==64&&t[1]==256&&t[2]==64&&t[3]==32);
    assert(nb_target_plan(158,t)&&t[0]==158&&t[3]==39);
    assert(!nb_target_plan(0,t)&&!nb_target_plan(256,t));
    assert(nb_target_plan(112,b.targets));
    b.step=1;
    nb_settle_begin(&b,sample(10197,7800),0);
    /* Reproduce the v2 premature high acceptance: these old-exposure
       frames still drift slightly upwards before the ISP applies target. */
    const unsigned q[]={10491,10628,10751,10826};
    for(unsigned i=0;i<4;i++)assert(!nb_settle_sample(&b,sample(q[i],7500),20+38*i));
    /* A genuine high exposure; refuse before the explicit time and frame floors. */
    for(unsigned i=4;i<10;i++)assert(!nb_settle_sample(&b,sample(24000,2300),20+38*i));
    for(unsigned i=10;i<12;i++)assert(!nb_settle_sample(&b,sample(24000,2300),20+38*i));
    assert(nb_settle_sample(&b,sample(24000,2300),20+38*12));
    b.step=2;nb_settle_begin(&b,sample(24000,2300),0);
    /* Wrong direction, however stable, must never pass. */
    for(unsigned i=0;i<24;i++)assert(!nb_settle_sample(&b,sample(25000,2300),40*i));
    for(unsigned i=0;i<3;i++)assert(!nb_settle_sample(&b,sample(17000,4000),1000+i*40));
    assert(!nb_settle_sample(&b,sample(17000,4000),1120));
    assert(nb_settle_sample(&b,sample(17000,4000),1160));
    puts("Native bracket mapping and stale/negative-direction convergence tests PASS");
}
