/* SPDX-License-Identifier: GPL-2.0-or-later
 * SkeuSE native arm64 VideoToolbox decode service, AI-assisted.
 * Process-local FigServer, hardware-required AVC and acknowledged global IOSurface leases.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dlfcn.h>
#include <pthread.h>
#include <unistd.h>
#include <sys/time.h>
#include <inttypes.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <signal.h>
#include "wire.h"
typedef void *Ref;
typedef int32_t Status;
typedef struct { int64_t value; int32_t timescale; uint32_t flags; int64_t epoch; } Time;
typedef struct { Time duration,pts,dts; } Timing;
typedef void (*Output)(void *,void *,Status,uint32_t,Ref,Time,Time);
typedef struct {Output callback;void *context;} Callback;
static struct {
 Ref *def,*nullalloc,*trueval,*falseval;
 const void *dk,*dv;
 Ref (*createDict)(Ref,long,const void *,const void *);
 void (*set)(Ref,Ref,Ref); Ref (*number)(Ref,int,const void *);
 Ref (*string)(Ref,const char *,uint32_t); Ref (*data)(Ref,const uint8_t *,long);
 void (*release)(Ref);Ref (*retain)(Ref);void (*show)(Ref);
 Ref *atoms,*pixelFmt,*ioProps,*requireHW,*enableHW,*usingHW,*notSync;
 Ref (*attachments)(Ref,uint8_t);Ref (*arrayAt)(Ref,long);
 Status (*format)(Ref,uint32_t,int32_t,int32_t,Ref,Ref *);
 Status (*formatAVC)(Ref,size_t,const uint8_t*const*,const size_t*,int,Ref*);
 Status (*block)(Ref,void*,size_t,Ref,const void*,size_t,size_t,uint32_t,Ref*);
 Status (*replace)(const void*,Ref,size_t,size_t);
 Status (*sample)(Ref,Ref,uint8_t,void*,void*,Ref,long,long,const Timing*,long,const size_t*,Ref*);
 Status (*create)(Ref,Ref,Ref,Ref,const Callback*,Ref*);
 Status (*decode)(Ref,Ref,uint32_t,void*,uint32_t*);
 Status (*finish)(Ref); Status (*wait)(Ref);void (*invalidate)(Ref);
 Status (*copyProp)(Ref,Ref,Ref,Ref*);
 uint32_t (*pixel)(Ref);size_t (*width)(Ref),(*height)(Ref);
 Ref (*surface)(Ref);
 uint32_t (*surfaceID)(Ref); Ref *global;
} a;
#define REQ(dst,h,n) do{*(void**)(&a.dst)=dlsym(h,n);if(!a.dst){fprintf(stderr,"missing %s\n",n);return 1;}}while(0)
#define OPT(dst,h,n) do{*(void**)(&a.dst)=dlsym(h,n);}while(0)
static Ref load(const char *path){Ref h=dlopen(path,RTLD_NOW|RTLD_GLOBAL);if(!h)fprintf(stderr,"dlopen %s: %s\n",path,dlerror());return h;}
static int resolve(int local){
 Ref cf=load("/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation");
 Ref cm=load("/System/Library/Frameworks/CoreMedia.framework/CoreMedia");
 Ref cv=load("/System/Library/Frameworks/CoreVideo.framework/CoreVideo");
 if(!cf||!cm||!cv)return 1;
 if(local){void (*init)(void)=dlsym(cm,"FigServer_Initialize");uint8_t(*is)(void)=dlsym(cm,"FigServer_IsServerProcess");
  if(!init||!is){puts("FigServer local functions unavailable");return 1;}
  printf("local before=%d\n",is());init();printf("local after=%d\n",is());if(!is())return 1;}
 Ref vt=load("/System/Library/Frameworks/VideoToolbox.framework/VideoToolbox");if(!vt)return 1;
 REQ(def,cf,"kCFAllocatorDefault");REQ(nullalloc,cf,"kCFAllocatorNull");REQ(trueval,cf,"kCFBooleanTrue");REQ(falseval,cf,"kCFBooleanFalse");
 REQ(dk,cf,"kCFTypeDictionaryKeyCallBacks");REQ(dv,cf,"kCFTypeDictionaryValueCallBacks");
 REQ(createDict,cf,"CFDictionaryCreateMutable");REQ(set,cf,"CFDictionarySetValue");REQ(number,cf,"CFNumberCreate");
 REQ(string,cf,"CFStringCreateWithCString");REQ(data,cf,"CFDataCreate");REQ(release,cf,"CFRelease");REQ(retain,cf,"CFRetain");OPT(show,cf,"CFShow");
 REQ(atoms,cm,"kCMFormatDescriptionExtension_SampleDescriptionExtensionAtoms");
 REQ(format,cm,"CMVideoFormatDescriptionCreate");OPT(formatAVC,cm,"CMVideoFormatDescriptionCreateFromH264ParameterSets");
 REQ(block,cm,"CMBlockBufferCreateWithMemoryBlock");REQ(replace,cm,"CMBlockBufferReplaceDataBytes");REQ(sample,cm,"CMSampleBufferCreate");
 OPT(attachments,cm,"CMSampleBufferGetSampleAttachmentsArray");OPT(arrayAt,cf,"CFArrayGetValueAtIndex");OPT(notSync,cm,"kCMSampleAttachmentKey_NotSync");
 REQ(pixelFmt,cv,"kCVPixelBufferPixelFormatTypeKey");REQ(ioProps,cv,"kCVPixelBufferIOSurfacePropertiesKey");
 REQ(pixel,cv,"CVPixelBufferGetPixelFormatType");REQ(width,cv,"CVPixelBufferGetWidth");REQ(height,cv,"CVPixelBufferGetHeight");
 REQ(surface,cv,"CVPixelBufferGetIOSurface");
 Ref ios=load("/System/Library/PrivateFrameworks/IOSurface.framework/IOSurface"); if(!ios)return 1;
 REQ(surfaceID,ios,"IOSurfaceGetID");OPT(global,ios,"kIOSurfaceIsGlobal");
 REQ(create,vt,"VTDecompressionSessionCreate");REQ(decode,vt,"VTDecompressionSessionDecodeFrame");
 REQ(finish,vt,"VTDecompressionSessionFinishDelayedFrames");REQ(wait,vt,"VTDecompressionSessionWaitForAsynchronousFrames");
 REQ(invalidate,vt,"VTDecompressionSessionInvalidate");OPT(copyProp,vt,"VTSessionCopyProperty");
 OPT(requireHW,vt,"kVTVideoDecoderSpecification_RequireHardwareAcceleratedVideoDecoder");
 OPT(enableHW,vt,"kVTVideoDecoderSpecification_EnableHardwareAcceleratedVideoDecoder");
 OPT(usingHW,vt,"kVTDecompressionPropertyKey_UsingHardwareAcceleratedVideoDecoder");
 printf("symbols requireHW=%d enableHW=%d usingHW=%d\n",!!a.requireHW,!!a.enableHW,!!a.usingHW);
 return 0;
}

typedef struct {uint32_t codec,w,h,extra_len;uint8_t*extra;} Stream;
static Status format(Stream*s,Ref*out){
 if(s->codec==0x61766331&&a.formatAVC){
  const uint8_t*ps[64];size_t sizes[64],i=6,n=0;unsigned count=s->extra[5]&31;
  for(unsigned group=0;group<2;group++){
   for(unsigned j=0;j<count;j++){if(i+2>s->extra_len||n>=64)return -1;size_t len=((size_t)s->extra[i]<<8)|s->extra[i+1];i+=2;if(!len||i+len>s->extra_len)return -1;ps[n]=s->extra+i;sizes[n++]=len;i+=len;}
   if(!group){if(i>=s->extra_len)return -1;count=s->extra[i++];}}
  Status e=a.formatAVC(*a.def,n,ps,sizes,(s->extra[4]&3)+1,out);printf("formatAVC=%d\n",e);if(!e&&*out)return 0;
  if(*out){a.release(*out);*out=NULL;}
 }
 Ref atoms=a.createDict(*a.def,0,a.dk,a.dv),ext=a.createDict(*a.def,0,a.dk,a.dv);
 Ref key=a.string(*a.def,s->codec==0x61766331?"avcC":"hvcC",0x08000100),d=a.data(*a.def,s->extra,s->extra_len);
 if(!atoms||!ext||!key||!d){if(atoms)a.release(atoms);if(ext)a.release(ext);if(key)a.release(key);if(d)a.release(d);return -1;}
 a.set(atoms,key,d);a.set(ext,*a.atoms,atoms);
 Status e=a.format(*a.def,s->codec,(int32_t)s->w,(int32_t)s->h,ext,out);
 a.release(atoms);a.release(ext);a.release(key);a.release(d);printf("format_generic=%d\n",e);return e;
}
typedef struct { pthread_mutex_t mu; Ref session; SKFrame frames[SK_MAX_OUTPUT]; Ref held[SK_MAX_OUTPUT]; unsigned count; int overflow; } Session;
static void callback(void*ctx,void*src,Status status,uint32_t flags,Ref image,Time pts,Time dur){
 Session*s=ctx;pthread_mutex_lock(&s->mu);
 if(s->count>=SK_MAX_OUTPUT){s->overflow=1;pthread_mutex_unlock(&s->mu);return;}
 unsigned k=s->count++;SKFrame*f=&s->frames[k];memset(f,0,sizeof(*f));
 f->seq=(uint32_t)(uintptr_t)src;f->status=status;f->flags=flags;f->pts=(SKTime){pts.value,pts.timescale,pts.flags,pts.epoch};f->dur=(SKTime){dur.value,dur.timescale,dur.flags,dur.epoch};
 if(!status&&image){Ref surf=a.surface(image);f->id=surf?a.surfaceID(surf):0;f->w=(uint32_t)a.width(image);f->h=(uint32_t)a.height(image);f->pixel=a.pixel(image);if(f->id)s->held[k]=a.retain(image);else f->status=-12909;}
 else if(!status)f->flags|=2;
 pthread_mutex_unlock(&s->mu);
}
static void release_outputs(Session*s){pthread_mutex_lock(&s->mu);for(unsigned i=0;i<s->count;i++){if(s->held[i])a.release(s->held[i]);s->held[i]=NULL;}s->count=0;s->overflow=0;pthread_mutex_unlock(&s->mu);}
static Status create_session(Session*s,SKReq*q,uint8_t*extra,Ref*outfmt){
 Stream st={0x61766331,q->w,q->h,q->length,extra};Ref fmt=NULL,attrs=NULL,io=NULL,spec=NULL,num=NULL;Status e=-12911;
 if(q->w<2||q->h<2||q->w>4096||q->h>4096||(q->w&1)||(q->h&1)||q->length<7||q->length>SK_MAX_EXTRADATA||!a.global||!a.requireHW)return e;
 if(format(&st,&fmt)||!fmt)goto end;
 attrs=a.createDict(*a.def,0,a.dk,a.dv);io=a.createDict(*a.def,0,a.dk,a.dv);spec=a.createDict(*a.def,0,a.dk,a.dv);
 if(!attrs||!io||!spec)goto end;
 int32_t pixel=0x34323076;num=a.number(*a.def,3,&pixel);if(!num)goto end;
 a.set(spec,*a.requireHW,*a.trueval);if(a.enableHW)a.set(spec,*a.enableHW,*a.trueval);a.set(io,*a.global,*a.trueval);a.set(attrs,*a.ioProps,io);a.set(attrs,*a.pixelFmt,num);
 Callback cb={callback,s};e=a.create(*a.def,fmt,spec,attrs,&cb,&s->session);
 if(!e&&!s->session)e=-12911;
 if(!e){*outfmt=fmt;fmt=NULL;}
end:if(fmt)a.release(fmt);if(attrs)a.release(attrs);if(io)a.release(io);if(spec)a.release(spec);if(num)a.release(num);
 printf("session create %ux%u status=%d\n",q->w,q->h,e);return e;
}
/* Keep format reference separately: the session does not expose it publicly. */
static Time native_time(SKTime t){Time n={t.value,t.scale,t.flags,t.epoch};return n;}
static Status submit(Session*s,Ref fmt,SKReq*q,uint8_t*data){
 Ref bb=NULL,sb=NULL;Status e=a.block(*a.def,NULL,q->length,*a.def,NULL,0,q->length,1,&bb);
 if(!e&&bb)e=a.replace(data,bb,0,q->length);
 if(!e&&bb){Timing t={native_time(q->dur),native_time(q->pts),native_time(q->dts)};size_t size=q->length;e=a.sample(*a.def,bb,1,NULL,NULL,fmt,1,1,&t,1,&size,&sb);}
 if(bb)a.release(bb);
 if(!e&&sb){if((q->flags&1)==0&&a.attachments&&a.arrayAt&&a.notSync){Ref arr=a.attachments(sb,1);if(arr){Ref d=a.arrayAt(arr,0);if(d)a.set(d,*a.notSync,*a.trueval);}}
  uint32_t flags=0;e=a.decode(s->session,sb,1,(void*)(uintptr_t)q->seq,&flags);
  // No temporal-processing flag: wait only for asynchronous work, not a GOP flush.
  if(!e)e=a.wait(s->session);
 }else if(!e)e=-12902;
 if(sb)a.release(sb);
 return e;
}
static int reply(int fd,Session*s,Status status){
 pthread_mutex_lock(&s->mu);SKReply r={SK_MAGIC,s->count,s->overflow?-12909:status,0};
 int err=sk_write(fd,&r,sizeof(r))||sk_write(fd,s->frames,r.count*sizeof(SKFrame));
 pthread_mutex_unlock(&s->mu);return err;
}
static pthread_mutex_t active_mu=PTHREAD_MUTEX_INITIALIZER;static unsigned active=0;
static void*serve(void*arg){
 int fd=(int)(intptr_t)arg;Session s={0};pthread_mutex_init(&s.mu,NULL);Ref fmt=NULL;unsigned calls=0;Status last=0;
 for(;;){
  SKReq q;if(sk_read(fd,&q,sizeof(q))||q.magic!=SK_MAGIC||q.length>SK_MAX_PACKET)break;
  if(q.command!=SK_CREATE&&q.command!=SK_DECODE&&q.command!=SK_FINISH&&q.command!=SK_ACK)break;
  if((q.command==SK_CREATE&&(!q.length||q.length>SK_MAX_EXTRADATA||s.session))||
     (q.command==SK_DECODE&&(!s.session||!fmt||!q.seq||!q.length))||
     ((q.command==SK_ACK||q.command==SK_FINISH)&&(q.length||!s.session)))break;
  uint8_t*data=q.length?malloc(q.length):NULL;if(q.length&&(!data||sk_read(fd,data,q.length))){free(data);break;}
  // A client must explicitly release the previous response before new decoding.
  if(q.command==SK_ACK){release_outputs(&s);free(data);if(reply(fd,&s,0))break;continue;}
  pthread_mutex_lock(&s.mu);int outstanding=s.count!=0;pthread_mutex_unlock(&s.mu);if(outstanding){free(data);break;}
  Status e=0;
  if(q.command==SK_CREATE){
   e=create_session(&s,&q,data,&fmt);
  }else if(q.command==SK_DECODE){calls++;e=submit(&s,fmt,&q,data);}
  else {if(!s.session)e=-12902;else{e=a.finish(s.session);Status w=a.wait(s.session);if(!e)e=w;if(e)printf("finish status=%d calls=%u\n",e,calls);}}
  free(data);if(e)last=e;
  if(reply(fd,&s,e))break;
  if(e&&q.command==SK_CREATE)break;
 }
 if(s.session){a.invalidate(s.session);a.release(s.session);}release_outputs(&s);if(fmt)a.release(fmt);close(fd);pthread_mutex_destroy(&s.mu);
 printf("disconnect frames=%u last=%d\n",calls,last);pthread_mutex_lock(&active_mu);active--;pthread_mutex_unlock(&active_mu);return NULL;
}
int main(void){
 setvbuf(stdout,NULL,_IOLBF,0);signal(SIGPIPE,SIG_IGN);
 if(getuid()!=501){fprintf(stderr,"requires mobile user\n");return 1;}
 if(resolve(1))return 2;
 int server=socket(AF_UNIX,SOCK_STREAM,0);if(server<0){perror("socket");return 2;}
 struct sockaddr_un sa;sk_addr(&sa);umask(0077);unlink(SK_SOCKET);
 if(bind(server,(struct sockaddr*)&sa,sizeof(sa))||chmod(SK_SOCKET,0600)||listen(server,8)){perror("bind/listen");return 2;}
 printf("SkeuSE H264 hardware bridge v1.1 ready uid=%u\n",(unsigned)getuid());
 for(;;){int fd=accept(server,NULL,NULL);if(fd<0){if(errno==EINTR)continue;break;}
#ifdef __APPLE__
 uid_t uid;gid_t gid;if(getpeereid(fd,&uid,&gid)||!(uid==0||uid==501)){close(fd);continue;}
#endif
 pthread_mutex_lock(&active_mu);if(active>=8){pthread_mutex_unlock(&active_mu);close(fd);continue;}active++;pthread_mutex_unlock(&active_mu);
 // No idle receive timeout: a paused player keeps its session. Bound send and client-side waits.
 struct timeval t={10,0};setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&t,sizeof(t));
 pthread_t th;if(pthread_create(&th,NULL,serve,(void*)(intptr_t)fd)){close(fd);pthread_mutex_lock(&active_mu);active--;pthread_mutex_unlock(&active_mu);}else pthread_detach(th);
 }
 close(server);unlink(SK_SOCKET);return 1;
}
