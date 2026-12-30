/* SPDX-License-Identifier: GPL-2.0-or-later
 * SkeuSE H264H2 native bridge trial. ABI adapted from SkeuSE's
 * h264sw_videodecoder.c, Copyright (C) 2026 KiwiOnGit.
 * AI-assisted; requires real-device verification before upstream submission.
 */
#include "client.h"
#include <pthread.h>
#include <fcntl.h>
#include <stdarg.h>
typedef struct{int32_t width,height;} Dims;
static struct{
 void*(*storage)(Ref);Status(*derive)(Ref,const void*,uint32_t,Ref*);
 Ref(*ext)(Ref,Ref);Dims(*dims)(Ref);
 Ref(*buffer)(Ref);size_t(*len)(Ref);Status(*bytes)(Ref,size_t,size_t,void*);
 SKTime(*pts)(Ref),(*dts)(Ref),(*dur)(Ref);
 Ref(*attachments)(Ref,uint8_t); Ref(*arrayAt)(Ref,long); long(*arrayCount)(Ref); Ref*notSync;Ref*trueValue;
 Ref(*get)(Ref,Ref);Ref(*string)(Ref,const char*,uint32_t);
 const uint8_t*(*data)(Ref);long(*size)(Ref);unsigned long(*type)(Ref),(*dataType)(void);
 uint32_t(*classID)(void);Status(*reg)(uint32_t,Status(*)(uint32_t,Ref,Ref*));
 Status(*setattrs)(Ref,Ref);Ref(*pool)(Ref);Status(*emit)(Ref,void*,Status,uint32_t,Ref);
 Ref*atoms;
} v;
static void logline(const char*fmt,...){char b[256];va_list a;va_start(a,fmt);int n=vsnprintf(b,sizeof(b),fmt,a);va_end(a);if(n<=0)return;if(n>=(int)sizeof(b))n=sizeof(b)-1;
 int fd=open("/Library/SkeuSEVideo/run/plugin.log",O_CREAT|O_APPEND|O_WRONLY|O_NOFOLLOW,0644);if(fd>=0){write(fd,b,(size_t)n);close(fd);}}
#define P(dst,h,n) do{*(void**)(&v.dst)=dlsym(h,n);if(!v.dst){logline("missing %s\n",n);return -1;}}while(0)
static int resolve(void){
 if(client_resolve())return -1;
 Ref cf=dlopen("/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation",RTLD_NOW);
 Ref cm=dlopen("/System/Library/Frameworks/CoreMedia.framework/CoreMedia",RTLD_NOW);
 Ref vt=dlopen("/System/Library/Frameworks/VideoToolbox.framework/VideoToolbox",RTLD_NOW);if(!cf||!cm||!vt)return -1;
 P(storage,cm,"CMBaseObjectGetDerivedStorage");P(derive,cm,"CMDerivedObjectCreate");P(ext,cm,"CMFormatDescriptionGetExtension");P(dims,cm,"CMVideoFormatDescriptionGetDimensions");
 P(buffer,cm,"CMSampleBufferGetDataBuffer");P(len,cm,"CMBlockBufferGetDataLength");P(bytes,cm,"CMBlockBufferCopyDataBytes");P(pts,cm,"CMSampleBufferGetPresentationTimeStamp");P(dts,cm,"CMSampleBufferGetDecodeTimeStamp");P(dur,cm,"CMSampleBufferGetDuration");P(atoms,cm,"kCMFormatDescriptionExtension_SampleDescriptionExtensionAtoms");
 P(attachments,cm,"CMSampleBufferGetSampleAttachmentsArray");P(arrayAt,cf,"CFArrayGetValueAtIndex");P(arrayCount,cf,"CFArrayGetCount");P(notSync,cm,"kCMSampleAttachmentKey_NotSync");P(trueValue,cf,"kCFBooleanTrue");
 P(get,cf,"CFDictionaryGetValue");P(string,cf,"CFStringCreateWithCString");P(data,cf,"CFDataGetBytePtr");P(size,cf,"CFDataGetLength");P(type,cf,"CFGetTypeID");P(dataType,cf,"CFDataGetTypeID");
 P(classID,vt,"VTVideoDecoderGetClassID");P(reg,vt,"VTRegisterVideoDecoder");P(setattrs,vt,"VTDecoderSessionSetPixelBufferAttributes");P(pool,vt,"VTDecoderSessionGetPixelBufferPool");P(emit,vt,"VTDecoderSessionEmitDecodedFrame");return 0;
}
#define PENDING 64
typedef struct{uint32_t seq,flags;void*ref;} Pending;
typedef struct{Ref session;int fd,mu_ok;uint32_t w,h,next;pthread_mutex_t mu;Pending p[PENDING];unsigned calls,emitted,errors,flushes,direct,fallback,copyerrors; int legacy_only;} Dec;
static Pending*find(Dec*d,uint32_t seq){for(unsigned i=0;i<PENDING;i++)if(d->p[i].seq==seq)return &d->p[i];return NULL;}
static void fail_all(Dec*d){for(unsigned i=0;i<PENDING;i++)if(d->p[i].seq){void*r=d->p[i].ref;d->p[i].seq=0;v.emit(d->session,r,-12909,2,NULL);d->errors++;}}
static void broken(Dec*d){if(d->fd>=0){close(d->fd);d->fd=-1;}fail_all(d);}
static int apply_response(Dec*d,SKReply*r,SKFrame*f){
 // Complete copies and release native leases before invoking any legacy callbacks.
 Ref outputs[SK_MAX_OUTPUT]={0};Status errors[SK_MAX_OUTPUT]={0};uint32_t flags[SK_MAX_OUTPUT]={0};
 Ref pool=v.pool(d->session);
 for(unsigned i=0;i<r->count;i++){
  Pending*p=find(d,f[i].seq);errors[i]=f[i].status;
  if(!p){logline("unknown sequence %u\n",f[i].seq);continue;}
  if((p->flags&2)||(!f[i].id&&!errors[i]))flags[i]=2;
  else if(!errors[i]){int unlock_error=0;
   if(!d->legacy_only)outputs[i]=copy_direct(pool,&f[i],d->w,d->h,&unlock_error);
   if(outputs[i])d->direct++;
   else{
    if(!d->legacy_only){d->legacy_only=1;logline("v1.1 direct copy failed; using v1 for session %ux%u seq=%u\n",d->w,d->h,f[i].seq);}
    if(!unlock_error)outputs[i]=copy_legacy(pool,&f[i],d->w,d->h);
    else logline("v1.1 unlock error; not retrying frame seq=%u\n",f[i].seq);
    if(outputs[i])d->fallback++;
   }
   if(!outputs[i]){errors[i]=-12909;d->copyerrors++;}}
  if(errors[i])flags[i]=2;
 }
 int ackerr=r->count&&ack(d->fd);
 if(ackerr){for(unsigned i=0;i<r->count;i++)if(outputs[i])c.release(outputs[i]);broken(d);return -1;}
 for(unsigned i=0;i<r->count;i++){Pending*p=find(d,f[i].seq);
  if(p){void*ref=p->ref;p->seq=0;if(errors[i])d->errors++;else if(outputs[i])d->emitted++;v.emit(d->session,ref,errors[i],flags[i],outputs[i]);}
  if(outputs[i])c.release(outputs[i]);
 }
 return 0;
}
static void finalize(Ref o){Dec*d=v.storage(o);if(d->mu_ok)pthread_mutex_lock(&d->mu);if(d->fd>=0)close(d->fd);d->fd=-1;
 logline("finalize calls=%u emitted=%u errors=%u flush=%u direct=%u fallback=%u copyerrors=%u\n",d->calls,d->emitted,d->errors,d->flushes,d->direct,d->fallback,d->copyerrors);
 if(d->mu_ok){pthread_mutex_unlock(&d->mu);pthread_mutex_destroy(&d->mu);d->mu_ok=0;}}
static Ref debug(Ref o){(void)o;return NULL;}
static Status cp(Ref o,Ref k,Ref a,void*out){(void)o;(void)k;(void)a;(void)out;return -12784;}
static Status sp(Ref o,Ref k,Ref val){(void)o;(void)k;(void)val;return 0;}
static Status start(Ref o,Ref session,Ref format){
 Dec*d=v.storage(o);d->fd=-1;d->session=session;d->next=1;d->legacy_only=!c.direct_ok;
 Dims dims=v.dims(format);if(dims.width<=0||dims.height<=0||dims.width>4096||dims.height>4096)return -12911;
 d->w=(uint32_t)dims.width;d->h=(uint32_t)dims.height;
 pthread_mutexattr_t ma;pthread_mutexattr_init(&ma);pthread_mutexattr_settype(&ma,PTHREAD_MUTEX_RECURSIVE);d->mu_ok=pthread_mutex_init(&d->mu,&ma)==0;pthread_mutexattr_destroy(&ma);if(!d->mu_ok)return -12911;
 Ref k=v.string(*c.def,"avcC",0x08000100);Ref ext=v.ext(format,*v.atoms);Ref avcc=ext&&k?v.get(ext,k):NULL;if(k)c.release(k);
 if(!avcc||v.type(avcc)!=v.dataType())return -12911;
 long n=v.size(avcc);if(n<7||n>(long)SK_MAX_EXTRADATA)return -12911;
 d->fd=connect_bridge();if(d->fd<0){logline("connect failed errno=%d\n",errno);return -12911;}
 SKReq q={0};q.magic=SK_MAGIC;q.command=SK_CREATE;q.length=(uint32_t)n;q.w=d->w;q.h=d->h;SKReply r;SKFrame f[SK_MAX_OUTPUT];
 if(request(d->fd,&q,v.data(avcc),&r,f)||r.status||r.count){logline("session create failed\n");close(d->fd);d->fd=-1;return -12911;}
 Ref at=attrs(d->w,d->h);Status e=at?v.setattrs(session,at):-12911;if(at)c.release(at);
 logline("start %ux%u avcc=%ld attrs=%d\n",d->w,d->h,n,e);return e;
}
static Status decode(Ref o,void*frame,Ref sample,uint32_t flags,uint32_t*info){
 Dec*d=v.storage(o);if(info)*info=0;if(!d->mu_ok)return -12902;pthread_mutex_lock(&d->mu);
 Status e=0;if(d->fd<0){e=-12902;goto end;}
 Ref bb=v.buffer(sample);size_t n=bb?v.len(bb):0;if(!n||n>SK_MAX_PACKET){e=-12902;goto end;}
 Pending*p=NULL;for(unsigned i=0;i<PENDING;i++)if(!d->p[i].seq){p=&d->p[i];break;}if(!p){e=-12909;goto end;}
 uint8_t*data=malloc(n);if(!data){e=-12902;goto end;}if(v.bytes(bb,0,n,data)){free(data);e=-12909;goto end;}
 if(!d->next)d->next=1;
 uint32_t seq=d->next++;p->seq=seq;p->ref=frame;p->flags=flags;
 SKReq q={0};q.magic=SK_MAGIC;q.command=SK_DECODE;q.seq=seq;q.length=(uint32_t)n;q.pts=v.pts(sample);q.dts=v.dts(sample);q.dur=v.dur(sample);
 Ref ar=v.attachments(sample,0);Ref a=ar&&v.arrayCount(ar)>0?v.arrayAt(ar,0):NULL;q.flags=!(a&&v.get(a,*v.notSync)==*v.trueValue);SKReply r;SKFrame f[SK_MAX_OUTPUT];d->calls++;
 int transport=request(d->fd,&q,data,&r,f);free(data);
 if(transport){logline("decode transport failed\n");broken(d);goto end;}
 if(apply_response(d,&r,f))goto end;
 if(r.status){Pending*prev=find(d,seq);if(prev){void*rf=prev->ref;prev->seq=0;v.emit(d->session,rf,r.status,2,NULL);d->errors++;}}
 if(find(d,seq)&&info)*info|=1;
 if(d->calls%600==0)logline("decode calls=%u emitted=%u errors=%u flush=%u direct=%u fallback=%u copyerrors=%u\n",d->calls,d->emitted,d->errors,d->flushes,d->direct,d->fallback,d->copyerrors);
end:pthread_mutex_unlock(&d->mu);return e;
}
static Status finish(Ref o){Dec*d=v.storage(o);if(!d->mu_ok)return 0;pthread_mutex_lock(&d->mu);
 if(d->fd>=0){SKReq q={0};q.magic=SK_MAGIC;q.command=SK_FINISH;SKReply r;SKFrame f[SK_MAX_OUTPUT];d->flushes++;
 if(request(d->fd,&q,NULL,&r,f)){broken(d);}else{apply_response(d,&r,f);if(r.status)logline("finish error=%d\n",r.status);}}
 fail_all(d);pthread_mutex_unlock(&d->mu);return 0;}
static Status supported(Ref o,Ref*out){(void)o;if(out)*out=c.dict(*c.def,0,c.dk,c.dv);return 0;}
static const struct{size_t ver,storage;void*eq,*fmt;void(*fin)(Ref);Ref(*dbg)(Ref);Status(*cp)(Ref,Ref,Ref,void*);Status(*sp)(Ref,Ref,Ref);void*rsv;} base={1,sizeof(Dec),0,0,finalize,debug,cp,sp,0};
static const struct{size_t ver;Status(*start)(Ref,Ref,Ref);Status(*decode)(Ref,void*,Ref,uint32_t,uint32_t*);Status(*supported)(Ref,Ref*);void*rsv[3];Status(*finish)(Ref);} cl={2,start,decode,supported,{0,0,0},finish};
static const struct{size_t ver;const void*b,*c;} vt={0,&base,&cl};
static Status create(uint32_t codec,Ref alloc,Ref*out){(void)codec;if(!out)return -12902;*out=NULL;Status e=v.derive(alloc,&vt,v.classID(),out);if(!e&&*out){Dec*d=v.storage(*out);d->fd=-1;}return e;}
__attribute__((visibility("default"))) void H264H2Register(void){if(resolve()){logline("resolve failed\n");return;}Status e=v.reg(0x61766331,create);logline("v1.1 register avc1 status=%d direct_api=%d\n",e,c.direct_ok);}
