/* Compare v2 to the actual v1 algorithm and report a host-only benchmark. */
#define _POSIX_C_SOURCE 200809L
#include "../src/hdr_fusion.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
extern int hdr_fuse_reference(const HdrInput f[3],HdrOutput o,unsigned w,unsigned h,HdrStats *s);
static unsigned rng=1234567;
static unsigned randval(void){rng=rng*1664525u+1013904223u;return rng>>24;}
static unsigned sat(int x){return x<0?0:x>255?255:x;}
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec/1e9;}
static void run(unsigned w,unsigned h,unsigned padding,unsigned shifted,int low,int high) {
    unsigned stride=w+padding;
    size_t ysize=(size_t)stride*h,total=ysize+ysize/2;
    uint8_t *p[5];
    for(unsigned i=0;i<5;i++){p[i]=malloc(total);assert(p[i]);memset(p[i],0xaa,total);}
    for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++) {
        unsigned m=(x*11u+y*7u+(x/19u)*53u+(y/17u)*29u)%256u;
        p[1][y*stride+x]=(uint8_t)m;
        p[0][y*stride+x]=(uint8_t)sat((int)m-low+(int)(randval()%5)-2);
        p[2][y*stride+x]=(uint8_t)sat((int)m+high+(int)(randval()%5)-2);
    }
    if(shifted)for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++)
        p[2][y*stride+x]=sat((int)p[1][y*stride+((x+3)%w)]+high);
    else for(unsigned y=h/4;y<h/4+h/16;y++)for(unsigned x=w/4;x<w/4+w/16;x++)
        p[2][y*stride+x]=(uint8_t)randval();
    for(unsigned i=0;i<3;i++)for(unsigned y=0;y<h/2;y++)for(unsigned x=0;x<w;x++)
        p[i][ysize+y*stride+x]=(uint8_t)randval();
    HdrInput f[3];for(unsigned i=0;i<3;i++)f[i]=(HdrInput){p[i],p[i]+ysize,stride,stride};
    HdrOutput a={p[3],p[3]+ysize,stride,stride}, b={p[4],p[4]+ysize,stride,stride};
    HdrStats sa={0},sb={0};
    double t=now();int r1=hdr_fuse_reference(f,a,w,h,&sa);double old=now()-t;
    t=now();int r2=hdr_fuse_nv12(f,b,w,h,&sb);double new=now()-t;
    assert(r1==r2);assert(!memcmp(&sa,&sb,sizeof(sa)));assert(!memcmp(p[3],p[4],total));
    printf("%ux%u stride=%u low/high=%d/%d rc=%d: exact pixels AND stats, v1 %.3f s, v2 %.3f s (%.2fx)\n",w,h,stride,low,high,r2,old,new,old/new);
    for(unsigned i=0;i<5;i++)free(p[i]);
}
int main(void){
    run(320,240,16,0,16,16);
    run(320,240,32,0,55,65);
    run(320,240,0,1,12,17);
    run(4032,3024,0,0,30,50);
    return 0;
}
