#include <assert.h>
#include <stdio.h>
#include "../src/hdr_settle.h"
static HDRLumaStats sample(unsigned mean,unsigned dark) {
    HDRLumaStats s={19481,19481*mean,dark,200,10};
    return s;
}
int main(void) {
    HdrSettle s;
    HDRLumaStats old=sample(55,6000),nw=sample(70,4100);
    hdr_settle_begin(&s,old,0);
    for(unsigned i=0;i<7;i++)assert(!hdr_settle_frame(&s,old));
    assert(!s.changed);
    assert(!hdr_settle_frame(&s,sample(61,5200)));
    assert(!hdr_settle_frame(&s,nw));
    assert(!hdr_settle_frame(&s,nw));
    assert(!hdr_settle_frame(&s,nw));
    assert(hdr_settle_frame(&s,nw));
    hdr_settle_begin(&s,old,1);
    for(unsigned i=0;i<3;i++)assert(!hdr_settle_frame(&s,old));
    assert(hdr_settle_frame(&s,old));
    /* Constant-luma transition can be detected in the dark-pixel tail. */
    hdr_settle_begin(&s,old,0);
    HDRLumaStats same_mean=sample(55,4700);
    assert(!hdr_settle_frame(&s,same_mean));
    assert(!hdr_settle_frame(&s,same_mean));
    assert(!hdr_settle_frame(&s,same_mean));
    assert(hdr_settle_frame(&s,same_mean));
    puts("Exposure-settling tests PASS");
}
