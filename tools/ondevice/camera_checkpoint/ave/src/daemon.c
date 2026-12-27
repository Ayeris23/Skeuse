#ifndef __APPLE__
#define _GNU_SOURCE 1
#endif
/* SkeuSE standalone AVE probe. GPL-2.0-or-later.
 * AI-assisted diagnostic; no system plugin or daemon changes. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dlfcn.h>
#include <unistd.h>
#include <sys/time.h>
#include "wire.h"
#include "sps_crop.h"
#include <signal.h>
#include <sys/stat.h>

typedef const void *CF;
typedef void *Obj;
typedef int32_t OSStatus;
typedef struct { int64_t value; int32_t timescale; uint32_t flags; int64_t epoch; } CMTime;
typedef void (*OutputCB)(void *, void *, OSStatus, uint32_t, Obj);

static struct {
    CF *kCFAllocatorDefault, *kCFBooleanTrue, *kCFBooleanFalse;
    const void *dk, *dv;
    Obj (*CFDictionaryCreateMutable)(CF, long, const void *, const void *);
    void (*CFDictionarySetValue)(Obj, CF, CF);
    CF (*CFNumberCreate)(CF, int, const void *);
    void (*CFRelease)(CF);
    void (*CFShow)(CF);
    CF *kCVPixelBufferIOSurfacePropertiesKey;
    CF *kCVPixelBufferPixelFormatTypeKey,*kCVPixelBufferWidthKey,*kCVPixelBufferHeightKey;
    OSStatus (*CVPixelBufferCreate)(CF, size_t, size_t, uint32_t, CF, Obj *);
    OSStatus (*CVPixelBufferCreateWithIOSurface)(CF,Obj,CF,Obj*);
    size_t (*CVPixelBufferGetWidthOfPlane)(Obj,size_t);
    OSStatus (*CVPixelBufferLockBaseAddress)(Obj, uint64_t);
    OSStatus (*CVPixelBufferUnlockBaseAddress)(Obj, uint64_t);
    void *(*CVPixelBufferGetBaseAddressOfPlane)(Obj, size_t);
    size_t (*CVPixelBufferGetBytesPerRowOfPlane)(Obj, size_t);
    Obj (*CVPixelBufferGetIOSurface)(Obj);
    void *(*CVPixelBufferGetBaseAddress)(Obj);
    size_t (*CVPixelBufferGetBytesPerRow)(Obj);
    size_t (*CVPixelBufferGetDataSize)(Obj);
    size_t (*CVPixelBufferGetPlaneCount)(Obj);
    size_t (*CVPixelBufferGetHeightOfPlane)(Obj,size_t);
    size_t (*CVPixelBufferGetWidth)(Obj);
    size_t (*CVPixelBufferGetHeight)(Obj);
    uint32_t (*CVPixelBufferGetPixelFormatType)(Obj);
    int (*IOSurfaceLock)(Obj,uint32_t,uint32_t*);
    int (*IOSurfaceUnlock)(Obj,uint32_t,uint32_t*);
    uint32_t (*IOSurfaceGetID)(Obj);
    Obj (*IOSurfaceLookup)(uint32_t);
    size_t (*IOSurfaceGetPlaneCount)(Obj);
    void *(*IOSurfaceGetBaseAddress)(Obj);
    size_t (*IOSurfaceGetAllocSize)(Obj);
    size_t (*IOSurfaceGetBytesPerRow)(Obj);
    size_t (*IOSurfaceGetWidth)(Obj);
    size_t (*IOSurfaceGetHeight)(Obj);
    void *(*IOSurfaceGetBaseAddressOfPlane)(Obj,size_t);
    size_t (*IOSurfaceGetBytesPerRowOfPlane)(Obj,size_t);
    size_t (*IOSurfaceGetHeightOfPlane)(Obj,size_t);
    size_t (*IOSurfaceGetWidthOfPlane)(Obj,size_t);
    size_t (*IOSurfaceGetBytesPerElementOfPlane)(Obj,size_t);
    OSStatus (*VTCopyVideoEncoderList)(CF,CF*);
    OSStatus (*VTCompressionSessionCreate)(CF,int32_t,int32_t,uint32_t,CF,CF,CF,OutputCB,void*,Obj*);
    OSStatus (*VTCompressionSessionEncodeFrame)(Obj,Obj,CMTime,CMTime,CF,void*,uint32_t*);
    OSStatus (*VTCompressionSessionCompleteFrames)(Obj,CMTime);
    void (*VTCompressionSessionInvalidate)(Obj);
    OSStatus (*VTSessionSetProperty)(Obj,CF,CF);
    OSStatus (*VTSessionCopyProperty)(Obj,CF,CF,CF*);
    CF *kVTVideoEncoderSpecification_RequireHardwareAcceleratedVideoEncoder;
    CF *kVTCompressionPropertyKey_UsingHardwareAcceleratedVideoEncoder;
    CF *kVTCompressionPropertyKey_RealTime, *kVTCompressionPropertyKey_AllowFrameReordering;
    CF *kVTCompressionPropertyKey_AverageBitRate, *kVTCompressionPropertyKey_ExpectedFrameRate;
    CF *kVTCompressionPropertyKey_EncoderID,*kVTEncodeFrameOptionKey_ForceKeyFrame,*kVTCompressionPropertyKey_MaxKeyFrameInterval;
    Obj (*CMSampleBufferGetDataBuffer)(Obj);
    size_t (*CMBlockBufferGetDataLength)(Obj);
    Obj (*CMSampleBufferGetFormatDescription)(Obj);
    OSStatus (*CMVideoFormatDescriptionGetH264ParameterSetAtIndex)(Obj,size_t,const uint8_t**,size_t*,size_t*,int*);
    OSStatus (*CMBlockBufferCopyDataBytes)(Obj,size_t,size_t,void*);
} a;

#define LOAD(h,n) do { a.n=dlsym(h,#n); if (!a.n) { fprintf(stderr,"missing %s\n",#n); return 1; } } while(0)
#define OPT(h,n) do { a.n=dlsym(h,#n); } while(0)
static int resolve(int local_mode) {
    void *cf=dlopen("/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation",RTLD_NOW);
    void *cv=dlopen("/System/Library/Frameworks/CoreVideo.framework/CoreVideo",RTLD_NOW);
    void *cm=dlopen("/System/Library/Frameworks/CoreMedia.framework/CoreMedia",RTLD_NOW);
    if (!cf || !cv || !cm) { fprintf(stderr,"dlopen CF/CV/CM failed: %s\n",dlerror()); return 1; }
    if (local_mode) {
        /* These exported functions and their signatures were verified in
         * the device's 14D27 cache disassembly. The initializer calls
         * dispatch_once, whose block sets the process-local server flag.
         * No direct writes, code patch, or Mach service registration. */
        void (*initialize)(void)=dlsym(cm,"FigServer_Initialize");
        uint8_t (*is_server)(void)=dlsym(cm,"FigServer_IsServerProcess");
        if(!initialize || !is_server) { puts("FigServer functions unavailable"); return 1; }
        printf("FigServer_IsServerProcess before=%u\n",(unsigned)is_server());
        initialize();
        unsigned server=is_server();
        printf("FigServer_IsServerProcess after=%u\n",server);
        if(server!=1) { puts("Local initialization did not take effect"); return 1; }
    }
    void *vt=dlopen("/System/Library/Frameworks/VideoToolbox.framework/VideoToolbox",RTLD_NOW);
    if (!vt) { fprintf(stderr,"dlopen VT failed: %s\n",dlerror()); return 1; }
    LOAD(cf,kCFAllocatorDefault); LOAD(cf,kCFBooleanTrue); LOAD(cf,kCFBooleanFalse);
    a.dk=dlsym(cf,"kCFTypeDictionaryKeyCallBacks"); a.dv=dlsym(cf,"kCFTypeDictionaryValueCallBacks");
    if (!a.dk || !a.dv) return 1;
    LOAD(cf,CFDictionaryCreateMutable); LOAD(cf,CFDictionarySetValue);
    LOAD(cf,CFNumberCreate); LOAD(cf,CFRelease); LOAD(cf,CFShow);
    LOAD(cv,kCVPixelBufferIOSurfacePropertiesKey);
    OPT(cv,kCVPixelBufferPixelFormatTypeKey); OPT(cv,kCVPixelBufferWidthKey); OPT(cv,kCVPixelBufferHeightKey);
    LOAD(cv,CVPixelBufferCreate); LOAD(cv,CVPixelBufferLockBaseAddress);
    LOAD(cv,CVPixelBufferUnlockBaseAddress); LOAD(cv,CVPixelBufferGetBaseAddressOfPlane);
    LOAD(cv,CVPixelBufferGetBytesPerRowOfPlane); LOAD(cv,CVPixelBufferGetIOSurface);
    LOAD(cv,CVPixelBufferGetBaseAddress); LOAD(cv,CVPixelBufferGetBytesPerRow);
    LOAD(cv,CVPixelBufferGetDataSize);
    LOAD(cv,CVPixelBufferGetWidthOfPlane);
    OPT(cv,CVPixelBufferCreateWithIOSurface);
    LOAD(cv,CVPixelBufferGetPlaneCount); LOAD(cv,CVPixelBufferGetHeightOfPlane);
    LOAD(cv,CVPixelBufferGetWidth); LOAD(cv,CVPixelBufferGetHeight); LOAD(cv,CVPixelBufferGetPixelFormatType);
    void *ios=dlopen("/System/Library/PrivateFrameworks/IOSurface.framework/IOSurface",RTLD_NOW);
    if (!ios) { fprintf(stderr,"IOSurface dlopen failed: %s\n",dlerror()); return 1; }
    LOAD(ios,IOSurfaceLookup);
    LOAD(ios,IOSurfaceLock); LOAD(ios,IOSurfaceUnlock); LOAD(ios,IOSurfaceGetID);
    LOAD(ios,IOSurfaceGetBaseAddress); LOAD(ios,IOSurfaceGetAllocSize);
    LOAD(ios,IOSurfaceGetBytesPerRow); LOAD(ios,IOSurfaceGetWidth); LOAD(ios,IOSurfaceGetHeight);
    LOAD(ios,IOSurfaceGetPlaneCount); LOAD(ios,IOSurfaceGetBaseAddressOfPlane);
    LOAD(ios,IOSurfaceGetBytesPerRowOfPlane); LOAD(ios,IOSurfaceGetHeightOfPlane);
    LOAD(ios,IOSurfaceGetWidthOfPlane); LOAD(ios,IOSurfaceGetBytesPerElementOfPlane);
    OPT(vt,VTCopyVideoEncoderList);
    LOAD(vt,VTCompressionSessionCreate); LOAD(vt,VTCompressionSessionEncodeFrame);
    LOAD(vt,VTCompressionSessionCompleteFrames); LOAD(vt,VTCompressionSessionInvalidate);
    LOAD(vt,VTSessionSetProperty); OPT(vt,VTSessionCopyProperty);
    OPT(vt,kVTVideoEncoderSpecification_RequireHardwareAcceleratedVideoEncoder);
    OPT(vt,kVTCompressionPropertyKey_UsingHardwareAcceleratedVideoEncoder);
    OPT(vt,kVTCompressionPropertyKey_RealTime);
    OPT(vt,kVTCompressionPropertyKey_AllowFrameReordering);
    OPT(vt,kVTCompressionPropertyKey_AverageBitRate);
    OPT(vt,kVTCompressionPropertyKey_ExpectedFrameRate);
    OPT(vt,kVTCompressionPropertyKey_EncoderID);
    OPT(vt,kVTEncodeFrameOptionKey_ForceKeyFrame);OPT(vt,kVTCompressionPropertyKey_MaxKeyFrameInterval);
    LOAD(cm,CMSampleBufferGetDataBuffer); LOAD(cm,CMBlockBufferGetDataLength);
    OPT(cm,CMSampleBufferGetFormatDescription); OPT(cm,CMVideoFormatDescriptionGetH264ParameterSetAtIndex);
    OPT(cm,CMBlockBufferCopyDataBytes);
    puts("Framework symbols resolved");
    Dl_info info;
    if (dladdr((void *)a.VTCompressionSessionCreate, &info) && info.dli_fname)
        printf("VTCompressionSessionCreate image=%s\n",info.dli_fname);
    return 0;
}

static void setprop(Obj s, CF *key, CF v, const char *name) {
    if (key && *key && v) printf("%s: %d\n",name,a.VTSessionSetProperty(s,*key,v));
    else printf("%s: symbol unavailable\n",name);
}
static void setint(Obj s, CF *key, int32_t v, const char *name) {
    CF n=a.CFNumberCreate(*a.kCFAllocatorDefault,3,&v);
    if(n) { setprop(s,key,n,name); a.CFRelease(n); }
}
static int hardware_status(Obj s) {
    CF result=NULL;
    if (!a.VTSessionCopyProperty || !a.kVTCompressionPropertyKey_UsingHardwareAcceleratedVideoEncoder) {
        puts("UsingHardwareAcceleratedVideoEncoder: unavailable"); return -1;
    }
    OSStatus err=a.VTSessionCopyProperty(s,*a.kVTCompressionPropertyKey_UsingHardwareAcceleratedVideoEncoder,
        *a.kCFAllocatorDefault,&result);
    int hw=-1;
    if (!err && result) {
        if (result==*a.kCFBooleanTrue) hw=1;
        if (result==*a.kCFBooleanFalse) hw=0;
    }
    printf("UsingHardwareAcceleratedVideoEncoder: status=%d value=%s\n",err,hw==1?"true":hw==0?"false":"unknown");
    if(result) a.CFRelease(result);
    return hw;
}

#include "repair_planes.h"
typedef struct {
    Hello h;
    uint8_t conf[MAX_CONF];
    uint8_t *au,*raw;
    size_t conf_len,au_len;
    int calls,valid,key,first;
} Output;
static int make_config(Output *o,Obj sample) {
    Obj desc=a.CMSampleBufferGetFormatDescription(sample);
    const uint8_t *sps=NULL,*pps=NULL;size_t ns=0,np=0,count=0;int hdr=0;
    if(!desc||a.CMVideoFormatDescriptionGetH264ParameterSetAtIndex(desc,0,&sps,&ns,&count,&hdr)||
       count!=2||hdr!=4||!sps||a.CMVideoFormatDescriptionGetH264ParameterSetAtIndex(desc,1,&pps,&np,NULL,NULL)||
       !pps||np<1||np>2048||(pps[0]&31)!=8)return 0;
    uint8_t rewritten[SPS_MAX];
    ns=crop_sps(sps,ns,rewritten,sizeof(rewritten),o->h.cw,o->h.ch,o->h.w,o->h.h);
    if(!ns||ns+np+16>MAX_CONF)return 0;
    uint8_t *p=o->conf;
    *p++=1;*p++=rewritten[1];*p++=rewritten[2];*p++=rewritten[3];*p++=0xff;*p++=0xe1;
    *p++=(uint8_t)(ns>>8);*p++=(uint8_t)ns;memcpy(p,rewritten,ns);p+=ns;
    *p++=1;*p++=(uint8_t)(np>>8);*p++=(uint8_t)np;memcpy(p,pps,np);p+=np;
    if(high_profile(rewritten[1])){*p++=0xfd;*p++=0xf8;*p++=0xf8;*p++=0;}
    o->conf_len=(size_t)(p-o->conf);
    return 1;
}
static uint32_t be32(const uint8_t *p){return (uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];}
static void put32(uint8_t *p,uint32_t x){p[0]=x>>24;p[1]=x>>16;p[2]=x>>8;p[3]=x;}
static void output_cb(void *opaque,void *frame,OSStatus err,uint32_t flags,Obj sample) {
    (void)frame;
    Output *o=opaque;o->calls++;
    if(err||!sample||o->calls!=1){printf("Invalid callback status=%d flags=0x%x calls=%d\n",err,flags,o->calls);return;}
    Obj bb=a.CMSampleBufferGetDataBuffer(sample);
    size_t n=bb?a.CMBlockBufferGetDataLength(bb):0;
    if(!n||n>MAX_AU||a.CMBlockBufferCopyDataBytes(bb,0,n,o->raw))return;
    if(o->first&&!make_config(o,sample)){puts("SPS/avcC crop failed");return;}
    size_t i=0,j=0;int vcl=0;
    while(i<n){
        if(n-i<4)return;
        uint32_t k=be32(o->raw+i);i+=4;if(!k||k>n-i)return;
        const uint8_t *p=o->raw+i;unsigned type=p[0]&31;
        uint8_t sps[SPS_MAX];
        size_t z=k;
        if(type==7){z=crop_sps(p,k,sps,sizeof(sps),o->h.cw,o->h.ch,o->h.w,o->h.h);if(!z)return;p=sps;}
        if(type==5)o->key=1;
        if(type>=1&&type<=5)vcl=1;
        if(z>MAX_AU-j||MAX_AU-j-z<4)return;
        put32(o->au+j,(uint32_t)z);j+=4;memcpy(o->au+j,p,z);j+=z;i+=k;
    }
    if(!vcl||(o->first&&!o->key))return;
    o->au_len=j;o->valid=1;
}
static int reply(int fd,int status,uint32_t conf,uint32_t bytes,uint32_t key) {
    Reply r={MAGIC,status,conf,bytes,key};return write_all(fd,&r,sizeof(r));
}
static int valid_hello(const Hello *h){
    return h->magic==MAGIC&&h->w>=16&&h->h>=16&&h->w<=1920&&h->h<=1920&&
      !((h->w|h->h)&1)&&h->cw==((h->w+15)&~15u)&&h->ch==((h->h+15)&~15u)&&
      h->stride==((h->cw+63)&~63u)&&h->surface&&h->alloc==h->stride*h->ch*3/2;
}
static void serve(int fd) {
    Output o={0};
    Obj spec=NULL,s=NULL,imported=NULL,pb=NULL,surf=NULL;
    PlaneRepair pr={0};uint32_t frames=0;uint64_t total=0;
    int started=0;
    if(read_all(fd,&o.h,sizeof(o.h)))return;
    if(!valid_hello(&o.h)){puts("Invalid geometry in session hello");goto done;}
    Hello *h=&o.h;
    printf("Session %ux%u coded=%ux%u stride=%u id=%u\n",h->w,h->h,h->cw,h->ch,h->stride,h->surface);
    CF alloc=*a.kCFAllocatorDefault;
    spec=a.CFDictionaryCreateMutable(alloc,1,a.dk,a.dv);
    if(!spec||!a.kVTVideoEncoderSpecification_RequireHardwareAcceleratedVideoEncoder)goto done;
    a.CFDictionarySetValue(spec,*a.kVTVideoEncoderSpecification_RequireHardwareAcceleratedVideoEncoder,*a.kCFBooleanTrue);
    OSStatus err=a.VTCompressionSessionCreate(alloc,h->cw,h->ch,0x61766331,spec,NULL,NULL,output_cb,&o,&s);
    printf("VTCompressionSessionCreate=%d\n",err);
    if(err||!s||hardware_status(s)!=1)goto done;
    setprop(s,a.kVTCompressionPropertyKey_RealTime,*a.kCFBooleanTrue,"RealTime");
    if(!a.kVTCompressionPropertyKey_AllowFrameReordering||
       a.VTSessionSetProperty(s,*a.kVTCompressionPropertyKey_AllowFrameReordering,*a.kCFBooleanFalse))goto done;
    setint(s,a.kVTCompressionPropertyKey_ExpectedFrameRate,30,"ExpectedFrameRate");
    setint(s,a.kVTCompressionPropertyKey_MaxKeyFrameInterval,30,"MaxKeyFrameInterval");
    setint(s,a.kVTCompressionPropertyKey_AverageBitRate,h->w>=1920||h->h>=1920?12000000:h->w>=1280||h->h>=1280?6000000:2000000,"AverageBitRate");
    imported=a.IOSurfaceLookup(h->surface);surf=imported;
    if(!surf||a.IOSurfaceGetID(surf)!=h->surface||
       repair_owned_surface(surf,h->cw,h->ch,&pr,h->words,h->alloc))goto done;
    err=a.CVPixelBufferCreateWithIOSurface(alloc,surf,NULL,&pb);
    if(err||!pb||check_cv_layout(pb,&surf,&pr,h->cw,h->ch,h->surface,h->words,h->alloc)!=1)goto done;
    o.raw=malloc(MAX_AU);o.au=malloc(MAX_AU);
    if(!o.raw||!o.au)goto done;
    if(reply(fd,0,0,0,0))goto done;
    started=1;
    uint32_t index=0;
    for(;;){
        Request q;
        if(read_all(fd,&q,sizeof(q)))break;
        if(q.magic!=MAGIC||q.index!=index||q.timescale<=0){puts("Invalid frame request / sequence");reply(fd,-1,0,0,0);break;}
        if(!ensure_cv_surface(pb,&surf,&pr,h->cw,h->ch,h->surface,h->words,h->alloc,"before encode")){
            reply(fd,-2,0,0,0);break;
        }
        o.first=index==0;o.calls=o.valid=o.key=0;o.conf_len=o.au_len=0;
        /* Use camera timestamps rather than imposing a synthetic constant frame rate. */
        CMTime pts={q.pts,q.timescale,1,0},duration={q.duration,q.duration_scale,1,0},invalid={0,0,0,0};
        if(duration.value<=0||duration.timescale<=0)duration=(CMTime){1,30,1,0};
        uint32_t flags=0;
        Obj frameopts=NULL;
        if(q.force&&a.kVTEncodeFrameOptionKey_ForceKeyFrame){
            frameopts=a.CFDictionaryCreateMutable(alloc,1,a.dk,a.dv);
            if(frameopts)a.CFDictionarySetValue(frameopts,*a.kVTEncodeFrameOptionKey_ForceKeyFrame,*a.kCFBooleanTrue);
        }
        err=a.VTCompressionSessionEncodeFrame(s,pb,pts,duration,frameopts,NULL,&flags);
        if(frameopts)a.CFRelease(frameopts);
        OSStatus drain=a.VTCompressionSessionCompleteFrames(s,invalid);
        if(err||drain||!o.valid||o.calls!=1){
            printf("Frame %u failed: submit=%d drain=%d calls=%d valid=%d\n",index,err,drain,o.calls,o.valid);
            reply(fd,-3,0,0,0);break;
        }
        if(reply(fd,0,(uint32_t)o.conf_len,(uint32_t)o.au_len,(uint32_t)o.key)||
           write_all(fd,o.conf,o.conf_len)||write_all(fd,o.au,o.au_len))break;
        frames++;index++;total+=o.au_len;
        if(frames==1||frames%30==0)printf("HW frame %u bytes=%zu key=%d\n",frames,o.au_len,o.key);
    }
done:
    if(!started)reply(fd,-4,0,0,0);
    if(s){a.VTCompressionSessionInvalidate(s);a.CFRelease(s);}
    if(pb)a.CFRelease(pb);
    if(imported)a.CFRelease(imported);
    if(spec)a.CFRelease(spec);
    free(o.raw);free(o.au);
    printf("Session end frames=%u bytes=%llu\n",frames,(unsigned long long)total);
}
int main(void) {
    setvbuf(stdout,NULL,_IOLBF,0);signal(SIGPIPE,SIG_IGN);umask(077);
    if(getuid()!=501||resolve(1)||!a.CVPixelBufferCreateWithIOSurface||
       !a.CMSampleBufferGetFormatDescription||!a.CMVideoFormatDescriptionGetH264ParameterSetAtIndex||
       !a.CMBlockBufferCopyDataBytes)return 1;
    int fd=socket(AF_UNIX,SOCK_STREAM,0);if(fd<0)return 1;
    struct sockaddr_un sa;socket_address(&sa);
    unlink(TRIAL_SOCKET);
    if(bind(fd,(struct sockaddr*)&sa,sizeof(sa))||chmod(TRIAL_SOCKET,0600)||listen(fd,2)){perror("listen");return 1;}
    puts("SkeuSE AVE hardware bridge ready");
    for(;;){
        int c=accept(fd,NULL,NULL);if(c<0){if(errno==EINTR)continue;perror("accept");return 1;}
#ifdef __APPLE__
        uid_t uid;gid_t gid;
        if(getpeereid(c,&uid,&gid)||uid!=501){close(c);continue;}
#endif
        /* Camera can idle with an open session. Client has a shorter I/O watchdog. */
        socket_options(c,60);serve(c);close(c);
    }
}
