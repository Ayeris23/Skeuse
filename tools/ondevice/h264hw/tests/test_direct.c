/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Host-only simulated surfaces: test validation, exact row copies, and ownership. */
#include "../client.h"
#include <assert.h>
typedef struct { uint8_t mem[256]; size_t w,h,stride[2],off[2],alloc; uint32_t id,pixel;
                 unsigned lock_attempt,locked,unlocked,released; int fail_lock,fail_unlock; } Buf;
static Buf src,dst;
static Ref allocator;
static Buf* b(Ref r){return r;}
static Ref lookup(uint32_t id){return id==src.id?&src:NULL;}
static uint32_t id(Ref r){return b(r)->id;}
static size_t alloc(Ref r){return b(r)->alloc;}
static void *base(Ref r){return b(r)->mem;}
static void *plane(Ref r,size_t j){return b(r)->mem+b(r)->off[j];}
static size_t stride(Ref r,size_t j){return b(r)->stride[j];}
static size_t width(Ref r){return b(r)->w;}
static size_t height(Ref r){return b(r)->h;}
static size_t pw(Ref r,size_t j){return b(r)->w/(j?2:1);}
static size_t ph(Ref r,size_t j){return b(r)->h/(j?2:1);}
static size_t count(Ref r){(void)r;return 2;}
static uint32_t pixel(Ref r){return b(r)->pixel;}
static Ref surface(Ref r){return r;}
static void release(Ref r){b(r)->released++;}
static Status lock(Ref r,uint64_t f){(void)f;b(r)->lock_attempt++;if(b(r)->fail_lock)return -1;b(r)->locked++;return 0;}
static Status unlock(Ref r,uint64_t f){(void)f;b(r)->unlocked++;return b(r)->fail_unlock?-1:0;}
static Status ioLock(Ref r,uint32_t f,uint32_t*seed){assert(f==1&&seed);return lock(r,f);}
static Status ioUnlock(Ref r,uint32_t f,uint32_t*seed){assert(f==1&&seed);return unlock(r,f);}
static Status poolFrame(Ref a,Ref p,Ref*out){(void)a;(void)p;*out=&dst;return 0;}
static void setup(size_t s,size_t d){
 memset(&src,0,sizeof(src));memset(&dst,0,sizeof(dst));
 src.w=dst.w=8;src.h=dst.h=4;src.id=1;dst.id=2;
 src.pixel=dst.pixel=0x34323076;
 src.alloc=dst.alloc=sizeof(src.mem);
 src.stride[0]=src.stride[1]=s;
 dst.stride[0]=dst.stride[1]=d;
 src.off[1]=s*4+16;dst.off[1]=d*4+16;
 memset(dst.mem,0xBA,sizeof(dst.mem));
 for(unsigned j=0;j<2;j++)for(size_t y=0;y<(j?2:4);y++)for(size_t x=0;x<8;x++)src.mem[src.off[j]+y*s+x]=(uint8_t)(x+9*y+80*j);
}
static void correct(void){
 for(unsigned j=0;j<2;j++)for(size_t y=0;y<(j?2:4);y++){
  assert(!memcmp(src.mem+src.off[j]+y*src.stride[j],dst.mem+dst.off[j]+y*dst.stride[j],8));
  for(size_t x=8;x<dst.stride[j];x++)assert(dst.mem[dst.off[j]+y*dst.stride[j]+x]==0xBA);
 }
 assert(src.locked==1&&src.unlocked==1&&src.released==1);
 assert(dst.locked==1&&dst.unlocked==1&&dst.released==0);
}
int main(void){
 c.direct_ok=1;c.def=&allocator;c.lookup=lookup;c.sid=id;c.alloc=alloc;c.ioBase=base;c.ioPlane=plane;c.ioStride=stride;
 c.ioW=width;c.ioH=height;c.ioPW=pw;c.ioPH=ph;c.ioCount=count;c.ioPixel=pixel;c.ioLock=ioLock;c.ioUnlock=ioUnlock;
 c.release=release;c.poolFrame=poolFrame;c.count=count;c.width=width;c.height=height;c.pixel=pixel;c.surface=surface;
 c.base=plane;c.stride=stride;c.pw=pw;c.ph=ph;c.lock=lock;c.unlock=unlock;
 SKFrame f={0};f.id=1;f.w=8;f.h=4;f.pixel=0x34323076;
 setup(8,8);assert(copy_direct(&dst,&f,8,4,NULL)==&dst);correct();
 setup(12,16);assert(copy_direct(&dst,&f,8,4,NULL)==&dst);correct();
 setup(8,8);src.stride[1]=7;assert(!copy_direct(&dst,&f,8,4,NULL));assert(src.released==1&&dst.released==1&&src.unlocked==1&&dst.unlocked==1);
 for(unsigned i=0;i<sizeof(dst.mem);i++)assert(dst.mem[i]==0xBA);
 setup(8,8);src.alloc=src.off[1]+7;assert(!copy_direct(&dst,&f,8,4,NULL));assert(dst.mem[0]==0xBA);
 setup(8,8);src.fail_lock=1;assert(!copy_direct(&dst,&f,8,4,NULL));assert(src.lock_attempt==1&&src.unlocked==0&&dst.released==1);
 setup(8,8);dst.fail_lock=1;assert(!copy_direct(&dst,&f,8,4,NULL));assert(src.unlocked==1&&dst.unlocked==0&&dst.released==1);
 setup(8,8);src.fail_unlock=1;int unlock_error=0;assert(!copy_direct(&dst,&f,8,4,&unlock_error)&&unlock_error);assert(src.unlocked==1&&dst.unlocked==1&&dst.released==1);
 setup(8,8);src.pixel=0;assert(!copy_direct(&dst,&f,8,4,NULL));assert(src.released==1&&src.locked==0);
 puts("PASS: contiguous/padded copies, invalid stride/span/format rejection, lock/unlock cleanup");
 return 0;
}
