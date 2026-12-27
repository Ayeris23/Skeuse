#include "../src/hdr_fusion.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define W 320
#define H 240
#define N (W*H)
static uint8_t data[3][N+N/2],dst[N+N/2];
static int sat(int x){return x<0?0:x>255?255:x;}
static unsigned pattern(unsigned x,unsigned y) {
    return (x*11u+y*7u+(x/19u)*53u+(y/17u)*29u)%256;
}
int main(void) {
    HdrInput in[3];HdrOutput out={dst,dst+N,W,W};HdrStats s;
    for(unsigned i=0;i<3;i++) {in[i]=(HdrInput){data[i],data[i]+N,W,W};memset(data[i]+N,128,N/2);}
    for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++) {
        unsigned m=pattern(x,y);
        data[0][y*W+x]=sat((int)m-16);
        data[1][y*W+x]=m;
        data[2][y*W+x]=sat((int)m+16);
    }
    assert(hdr_fuse_nv12(in,out,W,H,&s)==0);
    assert(s.low_majority>0 && s.high_majority>0);
    unsigned dark=0,light=0,changed=0;
    for(unsigned i=0;i<N;i++) {
        if(data[1][i]<36&&dst[i]>data[1][i])dark++;
        if(data[1][i]>232&&dst[i]<data[1][i])light++;
        if(dst[i]!=data[1][i])changed++;
    }
    assert(dark>100&&light>100&&changed>1000);
    for(unsigned i=N;i<sizeof(dst);i++)assert(dst[i]==128);
    for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++)data[2][y*W+x]=sat((int)pattern((x+3)%W,y)+16);
    assert(hdr_fuse_nv12(in,out,W,H,&s)==1);
    assert(!memcmp(dst,data[1],sizeof(dst)));
    assert(hdr_fuse_nv12(in,out,W-1,H,&s)==-1);
    puts("Fusion and translated-scene fallback tests PASS");
    return 0;
}
