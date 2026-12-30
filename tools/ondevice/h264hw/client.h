/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef SKCLIENT_H
#define SKCLIENT_H
#include "wire.h"
#include <stdio.h>
#include <stdlib.h>
#include <dlfcn.h>
typedef void *Ref;
typedef int32_t Status;
static struct {
 void(*release)(Ref);
 Ref*def;const void*dk,*dv;
 Ref(*dict)(Ref,long,const void*,const void*);
 void(*set)(Ref,Ref,Ref);
 Ref(*number)(Ref,int,const void*);
 Ref*pixelkey,*widthkey,*heightkey,*iokey;
 Ref(*lookup)(uint32_t);uint32_t(*sid)(Ref);
 size_t(*alloc)(Ref);void*(*ioBase)(Ref),*(*ioPlane)(Ref,size_t);
 size_t(*ioStride)(Ref,size_t);
 size_t(*ioW)(Ref),(*ioH)(Ref),(*ioCount)(Ref),(*ioPW)(Ref,size_t),(*ioPH)(Ref,size_t);
 uint32_t(*ioPixel)(Ref);
 Status(*ioLock)(Ref,uint32_t,uint32_t*),(*ioUnlock)(Ref,uint32_t,uint32_t*);
 int direct_ok;
 Status(*wrap)(Ref,Ref,Ref,Ref*);
 Status(*lock)(Ref,uint64_t),(*unlock)(Ref,uint64_t);
 size_t(*width)(Ref),(*height)(Ref),(*count)(Ref);
 uint32_t(*pixel)(Ref);Ref(*surface)(Ref);
 void*(*base)(Ref,size_t);
 size_t(*stride)(Ref,size_t),(*pw)(Ref,size_t),(*ph)(Ref,size_t);
 Status(*pool)(Ref,Ref,Ref,Ref*);
 Status(*poolFrame)(Ref,Ref,Ref*);
} c;
#define CR(dst,h,n) do{*(void**)(&c.dst)=dlsym(h,n);if(!c.dst){fprintf(stderr,"missing %s\n",n);return -1;}}while(0)
static int client_resolve(void){
 Ref cf=dlopen("/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation",RTLD_NOW);
 Ref cv=dlopen("/System/Library/Frameworks/CoreVideo.framework/CoreVideo",RTLD_NOW);
 Ref io=dlopen("/System/Library/PrivateFrameworks/IOSurface.framework/IOSurface",RTLD_NOW);
 if(!cf||!cv||!io)return -1;
 CR(release,cf,"CFRelease");CR(def,cf,"kCFAllocatorDefault");CR(dk,cf,"kCFTypeDictionaryKeyCallBacks");CR(dv,cf,"kCFTypeDictionaryValueCallBacks");
 CR(dict,cf,"CFDictionaryCreateMutable");CR(set,cf,"CFDictionarySetValue");CR(number,cf,"CFNumberCreate");
 CR(pixelkey,cv,"kCVPixelBufferPixelFormatTypeKey");CR(widthkey,cv,"kCVPixelBufferWidthKey");CR(heightkey,cv,"kCVPixelBufferHeightKey");CR(iokey,cv,"kCVPixelBufferIOSurfacePropertiesKey");
 CR(lookup,io,"IOSurfaceLookup");CR(sid,io,"IOSurfaceGetID");CR(alloc,io,"IOSurfaceGetAllocSize");CR(ioBase,io,"IOSurfaceGetBaseAddress");CR(ioPlane,io,"IOSurfaceGetBaseAddressOfPlane");CR(ioStride,io,"IOSurfaceGetBytesPerRowOfPlane");
 // Direct source access is optional for live playback. The v1 path remains available.
 #define DIRECT(dst,n) do { *(void**)(&c.dst)=dlsym(io,n); } while(0)
 DIRECT(ioW,"IOSurfaceGetWidth");DIRECT(ioH,"IOSurfaceGetHeight");DIRECT(ioCount,"IOSurfaceGetPlaneCount");
 DIRECT(ioPW,"IOSurfaceGetWidthOfPlane");DIRECT(ioPH,"IOSurfaceGetHeightOfPlane");DIRECT(ioPixel,"IOSurfaceGetPixelFormat");
 DIRECT(ioLock,"IOSurfaceLock");DIRECT(ioUnlock,"IOSurfaceUnlock");
 #undef DIRECT
 c.direct_ok=c.ioW&&c.ioH&&c.ioCount&&c.ioPW&&c.ioPH&&c.ioPixel&&c.ioLock&&c.ioUnlock;
 CR(wrap,cv,"CVPixelBufferCreateWithIOSurface");CR(lock,cv,"CVPixelBufferLockBaseAddress");CR(unlock,cv,"CVPixelBufferUnlockBaseAddress");
 CR(width,cv,"CVPixelBufferGetWidth");CR(height,cv,"CVPixelBufferGetHeight");CR(count,cv,"CVPixelBufferGetPlaneCount");CR(pixel,cv,"CVPixelBufferGetPixelFormatType");CR(surface,cv,"CVPixelBufferGetIOSurface");
 CR(base,cv,"CVPixelBufferGetBaseAddressOfPlane");CR(stride,cv,"CVPixelBufferGetBytesPerRowOfPlane");CR(pw,cv,"CVPixelBufferGetWidthOfPlane");CR(ph,cv,"CVPixelBufferGetHeightOfPlane");
 CR(pool,cv,"CVPixelBufferPoolCreate");CR(poolFrame,cv,"CVPixelBufferPoolCreatePixelBuffer");return 0;
}
static Ref attrs(uint32_t w,uint32_t h){
 Ref d=c.dict(*c.def,0,c.dk,c.dv),io=c.dict(*c.def,0,c.dk,c.dv);
 int32_t v=(int32_t)w;Ref nw=c.number(*c.def,3,&v);v=(int32_t)h;Ref nh=c.number(*c.def,3,&v);v=0x34323076;Ref nf=c.number(*c.def,3,&v);
 if(d&&io&&nw&&nh&&nf){c.set(d,*c.widthkey,nw);c.set(d,*c.heightkey,nh);c.set(d,*c.pixelkey,nf);c.set(d,*c.iokey,io);}
 else{if(d)c.release(d);d=NULL;}
 if(io)c.release(io);
 if(nw)c.release(nw);
 if(nh)c.release(nh);
 if(nf)c.release(nf);
 return d;
}
static inline int connect_bridge(void){
 int fd=socket(AF_UNIX,SOCK_STREAM,0);if(fd<0)return -1;
 struct sockaddr_un sa;sk_addr(&sa);sk_sockopts(fd);
 if(connect(fd,(struct sockaddr*)&sa,sizeof(sa))){close(fd);return -1;}
 return fd;
}
static inline int request(int fd,const SKReq*q,const uint8_t*data,SKReply*r,SKFrame*f){
 if(sk_write(fd,q,sizeof(*q))||(q->length&&sk_write(fd,data,q->length))||sk_read(fd,r,sizeof(*r))||r->magic!=SK_MAGIC||r->count>SK_MAX_OUTPUT||sk_read(fd,f,r->count*sizeof(*f)))return -1;
 return 0;
}
static inline int ack(int fd){
 SKReq q={0};q.magic=SK_MAGIC;q.command=SK_ACK;SKReply r;SKFrame f[SK_MAX_OUTPUT];
 return request(fd,&q,NULL,&r,f)||r.count||r.status;
}
static int span(Ref s,void*p,size_t stride,size_t h,size_t w){
 uintptr_t base=(uintptr_t)c.ioBase(s),ptr=(uintptr_t)p;size_t alloc=c.alloc(s);
 if(!base||!alloc||alloc>64u*1024u*1024u||base>UINTPTR_MAX-alloc||ptr<base||ptr>=base+alloc||!stride||stride<w||!h)return 0;
 return h<=(alloc-(size_t)(ptr-base))/stride;
}
/* A single visible-plane copy into the legacy session's OWN pool is intentional.
 * The native decoder's CVPixelBuffer is retained until ACK. The destination
 * belongs to old VideoToolbox, so release/reuse cannot race the decoder pool. */
static Ref copy_legacy(Ref pool,const SKFrame*f,uint32_t w,uint32_t h){
 if(!pool||!f->id||f->w!=w||f->h!=h||f->pixel!=0x34323076)return NULL;
 Ref surf=c.lookup(f->id),src=NULL,dst=NULL;int sl=0,dl=0,ok=0;
 if(!surf)return NULL;
 if(c.wrap(NULL,surf,NULL,&src)||!src)goto done;
 if(c.poolFrame(*c.def,pool,&dst)||!dst)goto done;
 if(c.count(src)!=2||c.count(dst)!=2||c.width(src)!=w||c.height(src)!=h||c.width(dst)!=w||c.height(dst)!=h||c.pixel(src)!=0x34323076||c.pixel(dst)!=0x34323076)goto done;
 if(c.lock(src,1))goto done;
 sl=1;
 if(c.lock(dst,0))goto done;
 dl=1;
 Ref actual=c.surface(src),target=c.surface(dst);
 if(!actual||c.sid(actual)!=f->id||!target)goto done;
 for(unsigned j=0;j<2;j++){
  size_t hh=j?h/2:h,ww=j?w/2:w,rs=c.stride(src,j),rd=c.stride(dst,j);
  void*ps=c.base(src,j),*pd=c.base(dst,j);
  if(c.pw(src,j)<ww||c.pw(dst,j)<ww||c.ph(src,j)<hh||c.ph(dst,j)<hh||ps!=c.ioPlane(actual,j)||rs!=c.ioStride(actual,j)||
     pd!=c.ioPlane(target,j)||rd!=c.ioStride(target,j)||!span(actual,ps,rs,hh,w)||!span(target,pd,rd,hh,w))goto done;
  for(size_t y=0;y<hh;y++)memcpy((uint8_t*)pd+y*rd,(uint8_t*)ps+y*rs,w);
 }
 ok=1;
done:
 if(dl&&c.unlock(dst,0))ok=0;
 if(sl&&c.unlock(src,1))ok=0;
 if(src)c.release(src);
 c.release(surf);
 if(!ok&&dst){c.release(dst);dst=NULL;}
 return dst;
}
/* No CVPixelBuffer wrapper for the imported source. The daemon lease is still
 * held until ACK; the returned destination belongs to legacy VideoToolbox.
 * Never use the no-sync lock option, and keep all legacy validation on the
 * destination. A padded native allocation is allowed within a bounded margin. */
static Ref copy_direct(Ref pool,const SKFrame*f,uint32_t w,uint32_t h,int*unlock_error){
 if(unlock_error)*unlock_error=0;
 if(!c.direct_ok||!pool||!f->id||f->w!=w||f->h!=h||f->pixel!=0x34323076||!w||!h||(w&1)||(h&1)||w>4096||h>4096)return NULL;
 Ref surf=c.lookup(f->id),dst=NULL;int sl=0,dl=0,ok=0;uint32_t seed=0;
 if(!surf)return NULL;
 if(c.sid(surf)!=f->id||c.ioPixel(surf)!=f->pixel||c.ioCount(surf)!=2||
    c.ioW(surf)<w||c.ioW(surf)>w+64||c.ioH(surf)<h||c.ioH(surf)>h+64)goto done;
 if(c.poolFrame(*c.def,pool,&dst)||!dst)goto done;
 if(c.count(dst)!=2||c.width(dst)!=w||c.height(dst)!=h||c.pixel(dst)!=f->pixel)goto done;
 if(c.ioLock(surf,1,&seed))goto done;
 sl=1;
 if(c.lock(dst,0))goto done;
 dl=1;
 Ref target=c.surface(dst);
 if(!target||c.sid(target)==f->id)goto done;
 // Validate BOTH planes before writing to either plane.
 size_t hh[2]={h,h/2},ww[2]={w,w/2},rs[2],rd[2];
 void*ps[2],*pd[2];
 for(unsigned j=0;j<2;j++){
  rs[j]=c.ioStride(surf,j);rd[j]=c.stride(dst,j);
  ps[j]=c.ioPlane(surf,j);pd[j]=c.base(dst,j);
  if(c.ioPW(surf,j)<ww[j]||c.ioPH(surf,j)<hh[j]||c.pw(dst,j)<ww[j]||c.ph(dst,j)<hh[j]||
     pd[j]!=c.ioPlane(target,j)||rd[j]!=c.ioStride(target,j)||
     !span(surf,ps[j],rs[j],hh[j],w)||!span(target,pd[j],rd[j],hh[j],w))goto done;
 }
 for(unsigned j=0;j<2;j++){
  // NV12: chroma has half as many rows but the same number of bytes per row.
  if(rs[j]==w&&rd[j]==w)memcpy(pd[j],ps[j],hh[j]*w);
  else for(size_t y=0;y<hh[j];y++)memcpy((uint8_t*)pd[j]+y*rd[j],(uint8_t*)ps[j]+y*rs[j],w);
 }
 ok=1;
done:
 if(dl&&c.unlock(dst,0)){ok=0;if(unlock_error)*unlock_error=1;}
 if(sl&&c.ioUnlock(surf,1,&seed)){ok=0;if(unlock_error)*unlock_error=1;}
 c.release(surf);
 if(!ok&&dst){c.release(dst);dst=NULL;}
 return dst;
}
#endif
