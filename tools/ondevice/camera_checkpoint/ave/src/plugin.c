/*
 * Skeuse - iOS 6.1.4 on iPhone SE (1st gen, A9).
 * Copyright (C) 2026  KiwiOnGit
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

/* 32-bit armv7s hardware-only trial using the original private VT encoder ABI. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <fcntl.h>
#include <unistd.h>
#include <dlfcn.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/time.h>

#include "wire.h"
#include "staging32.h"
#include <pthread.h>

typedef const void *CFTypeRef;
typedef const void *CFAllocatorRef;
typedef const void *CFStringRef;
typedef const void *CFDictionaryRef;
typedef void *CFMutableDictionaryRef;
typedef const void *CFArrayRef;
typedef const void *CFDataRef;
typedef const void *CFNumberRef;
typedef const void *CFBooleanRef;
typedef long CFIndex;
typedef int32_t OSStatus;
typedef uint32_t CMVideoCodecType;

typedef struct { int32_t width; int32_t height; } CMVideoDimensions;
typedef struct { int64_t value; int32_t timescale; uint32_t flags; int64_t epoch; } CMTime;
typedef struct { CMTime duration; CMTime presentationTimeStamp; CMTime decodeTimeStamp; } CMSampleTimingInfo;

/* Dynamic function pointers */
static CFAllocatorRef *p_kCFAllocatorDefault;
static CFAllocatorRef *p_kCFAllocatorMalloc;
static CFBooleanRef *p_kCFBooleanTrue;
static CFBooleanRef *p_kCFBooleanFalse;
static const void *p_kCFTypeDictionaryKeyCallBacks;
static const void *p_kCFTypeDictionaryValueCallBacks;

static CFStringRef (*p_CFStringCreateWithCString)(CFAllocatorRef, const char *, uint32_t);
static CFDataRef (*p_CFDataCreate)(CFAllocatorRef, const uint8_t *, CFIndex);
static CFNumberRef (*p_CFNumberCreate)(CFAllocatorRef, int, const void *);
static CFMutableDictionaryRef (*p_CFDictionaryCreateMutable)(CFAllocatorRef, CFIndex, const void *, const void *);
static const void *(*p_CFDictionaryGetValue)(CFDictionaryRef,const void*);
static CFStringRef *p_kVTEncodeFrameOptionKey_ForceKeyFrame;
static void (*p_CFDictionarySetValue)(CFMutableDictionaryRef, const void *, const void *);
static const void *(*p_CFArrayGetValueAtIndex)(CFArrayRef, CFIndex);
static CFIndex (*p_CFArrayGetCount)(CFArrayRef);
static void (*p_CFRelease)(CFTypeRef);

static OSStatus (*p_CMDerivedObjectCreate)(CFAllocatorRef, const void *, uint32_t, void **);
static void *(*p_CMBaseObjectGetDerivedStorage)(void *);
static OSStatus (*p_CMBlockBufferCreateWithMemoryBlock)(CFAllocatorRef, void *, size_t, CFAllocatorRef, const void *, size_t, size_t, uint32_t, void **);
static OSStatus (*p_CMSampleBufferCreate)(CFAllocatorRef, void *, uint8_t, void *, void *, void *, CFIndex, CFIndex, const CMSampleTimingInfo *, CFIndex, const size_t *, void **);
static CFArrayRef (*p_CMSampleBufferGetSampleAttachmentsArray)(void *, uint8_t);

static uint32_t (*p_CVPixelBufferGetPixelFormatType)(void *);
static size_t (*p_CVPixelBufferGetWidth)(void *);
static size_t (*p_CVPixelBufferGetHeight)(void *);
static OSStatus (*p_CVPixelBufferLockBaseAddress)(void *, uint32_t);
static OSStatus (*p_CVPixelBufferUnlockBaseAddress)(void *, uint32_t);
static void *(*p_CVPixelBufferGetBaseAddress)(void *);
static size_t (*p_CVPixelBufferGetBytesPerRow)(void *);
static void *(*p_CVPixelBufferGetBaseAddressOfPlane)(void *, size_t);
static size_t (*p_CVPixelBufferGetBytesPerRowOfPlane)(void *, size_t);
static size_t (*p_CVPixelBufferGetPlaneCount)(void *);
static size_t (*p_CVPixelBufferGetWidthOfPlane)(void *,size_t);
static size_t (*p_CVPixelBufferGetHeightOfPlane)(void *,size_t);
static void *(*p_CVPixelBufferGetIOSurface)(void *);

static uint32_t (*p_IOSurfaceGetID)(void *);
static CFStringRef *p_kIOSurfaceIsGlobal;

static uint32_t (*p_VTVideoEncoderGetClassID)(void);
static OSStatus (*p_VTRegisterVideoEncoder)(CMVideoCodecType, OSStatus (*)(CMVideoCodecType, CFAllocatorRef, void **));
static OSStatus (*p_VTEncoderSessionSetPixelBufferAttributes)(void *, CFDictionaryRef);
static OSStatus (*p_VTEncoderSessionCreateVideoFormatDescription)(void *, CMVideoCodecType, int32_t, int32_t, CFDictionaryRef, void **);
static OSStatus (*p_VTEncoderSessionEmitEncodedFrame)(void *, void *, OSStatus, uint32_t, void *);

static CFStringRef *p_kCVPixelBufferPixelFormatTypeKey;
static CFStringRef *p_kCVPixelBufferWidthKey;
static CFStringRef *p_kCVPixelBufferHeightKey;
static CFStringRef *p_kCVPixelBufferIOSurfacePropertiesKey;
static CFStringRef *p_kCMFormatDescriptionExtension_SampleDescriptionExtensionAtoms;
static CFStringRef *p_kCMSampleAttachmentKey_NotSync;

static int g_syms_ready = 0;

static void h264log(const char *fmt, ...) {
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n <= 0) return;
    if (n >= (int)sizeof(buf)) n = (int)sizeof(buf) - 1;
    int fd = open("/Library/SkeuSEAVETrial-v1/run/plugin.log", O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd >= 0) { (void)write(fd, buf, (size_t)n); close(fd); }
}

#define LOAD_SYM(h, name) do { \
    p_##name = dlsym(h, #name); \
    if (!p_##name) { h264log("[avetrial] missing sym %s\n", #name); return -1; } \
} while (0)

static int resolve_symbols(void) {
    if (g_syms_ready) return 0;
    void *hCF = dlopen("/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation", RTLD_LAZY);
    void *hCM = dlopen("/System/Library/Frameworks/CoreMedia.framework/CoreMedia", RTLD_LAZY);
    void *hCV = dlopen("/System/Library/Frameworks/CoreVideo.framework/CoreVideo", RTLD_LAZY);
    void *hVT = dlopen("/System/Library/Frameworks/VideoToolbox.framework/VideoToolbox", RTLD_LAZY);
    void *hIO = dlopen("/System/Library/PrivateFrameworks/IOSurface.framework/IOSurface", RTLD_LAZY);
    if (!hCF || !hCM || !hCV || !hVT) return -1;

    LOAD_SYM(hCF, kCFAllocatorDefault); LOAD_SYM(hCF, kCFAllocatorMalloc);
    LOAD_SYM(hCF, kCFBooleanTrue); LOAD_SYM(hCF, kCFBooleanFalse);
    p_kCFTypeDictionaryKeyCallBacks = dlsym(hCF, "kCFTypeDictionaryKeyCallBacks");
    p_kCFTypeDictionaryValueCallBacks = dlsym(hCF, "kCFTypeDictionaryValueCallBacks");
    LOAD_SYM(hCF, CFStringCreateWithCString); LOAD_SYM(hCF, CFDataCreate);
    LOAD_SYM(hCF, CFNumberCreate); LOAD_SYM(hCF, CFDictionaryCreateMutable);
    LOAD_SYM(hCF, CFDictionarySetValue);LOAD_SYM(hCF, CFDictionaryGetValue); LOAD_SYM(hCF, CFArrayGetValueAtIndex);
    LOAD_SYM(hCF, CFArrayGetCount); LOAD_SYM(hCF, CFRelease);

    LOAD_SYM(hCM, CMDerivedObjectCreate); LOAD_SYM(hCM, CMBaseObjectGetDerivedStorage);
    LOAD_SYM(hCM, CMBlockBufferCreateWithMemoryBlock); LOAD_SYM(hCM, CMSampleBufferCreate);
    LOAD_SYM(hCM, CMSampleBufferGetSampleAttachmentsArray);
    LOAD_SYM(hCM, kCMFormatDescriptionExtension_SampleDescriptionExtensionAtoms);
    LOAD_SYM(hCM, kCMSampleAttachmentKey_NotSync);

    LOAD_SYM(hCV, CVPixelBufferGetPixelFormatType); LOAD_SYM(hCV, CVPixelBufferGetWidth);
    LOAD_SYM(hCV, CVPixelBufferGetHeight); LOAD_SYM(hCV, CVPixelBufferLockBaseAddress);
    LOAD_SYM(hCV, CVPixelBufferUnlockBaseAddress); LOAD_SYM(hCV, CVPixelBufferGetBaseAddress);
    LOAD_SYM(hCV, CVPixelBufferGetBytesPerRow); LOAD_SYM(hCV, CVPixelBufferGetBaseAddressOfPlane);
    LOAD_SYM(hCV, CVPixelBufferGetBytesPerRowOfPlane);
    LOAD_SYM(hCV, CVPixelBufferGetPlaneCount);LOAD_SYM(hCV, CVPixelBufferGetWidthOfPlane);LOAD_SYM(hCV, CVPixelBufferGetHeightOfPlane);
    LOAD_SYM(hCV, kCVPixelBufferPixelFormatTypeKey); LOAD_SYM(hCV, kCVPixelBufferWidthKey);
    LOAD_SYM(hCV, kCVPixelBufferHeightKey);
    p_CVPixelBufferGetIOSurface = dlsym(hCV, "CVPixelBufferGetIOSurface");
    p_kCVPixelBufferIOSurfacePropertiesKey = dlsym(hCV, "kCVPixelBufferIOSurfacePropertiesKey");
    if (hIO) {
        p_IOSurfaceGetID = dlsym(hIO, "IOSurfaceGetID");
        p_kIOSurfaceIsGlobal = dlsym(hIO, "kIOSurfaceIsGlobal");
    }

    LOAD_SYM(hVT, VTVideoEncoderGetClassID); LOAD_SYM(hVT, VTRegisterVideoEncoder);
    LOAD_SYM(hVT, VTEncoderSessionSetPixelBufferAttributes);
    LOAD_SYM(hVT, VTEncoderSessionCreateVideoFormatDescription);
    LOAD_SYM(hVT, VTEncoderSessionEmitEncodedFrame);
    p_kVTEncodeFrameOptionKey_ForceKeyFrame=dlsym(hVT,"kVTEncodeFrameOptionKey_ForceKeyFrame");

    g_syms_ready = 1;
    return 0;
}

typedef struct {
    void *session,*fmtDesc;
    int32_t width,height;
    uint32_t frame_count;
    int fd,initialized,failed;
    Obj stage;
    Hello hello;
    pthread_mutex_t mutex;
} H264Encoder;
static OSStatus make_fmt_desc_from_avcc(H264Encoder *enc, const uint8_t *avcc, size_t len, void **outDesc) {
    CFDataRef avccData = p_CFDataCreate(*p_kCFAllocatorDefault, avcc, (CFIndex)len);
    CFStringRef kAvcC = p_CFStringCreateWithCString(*p_kCFAllocatorDefault, "avcC", 0x08000100);
    CFMutableDictionaryRef atoms = p_CFDictionaryCreateMutable(
        *p_kCFAllocatorDefault, 1, p_kCFTypeDictionaryKeyCallBacks, p_kCFTypeDictionaryValueCallBacks);
    CFMutableDictionaryRef exts = p_CFDictionaryCreateMutable(
        *p_kCFAllocatorDefault, 1, p_kCFTypeDictionaryKeyCallBacks, p_kCFTypeDictionaryValueCallBacks);
    if (!avccData || !kAvcC || !atoms || !exts) {
        if (exts) p_CFRelease(exts); if (atoms) p_CFRelease(atoms);
        if (kAvcC) p_CFRelease(kAvcC); if (avccData) p_CFRelease(avccData);
        return -12902;
    }
    p_CFDictionarySetValue(atoms, kAvcC, avccData);
    p_CFDictionarySetValue(exts, *p_kCMFormatDescriptionExtension_SampleDescriptionExtensionAtoms, atoms);
    OSStatus err = p_VTEncoderSessionCreateVideoFormatDescription(
        enc->session, 0x61766331u, enc->width, enc->height, exts, outDesc);
    p_CFRelease(exts); p_CFRelease(atoms); p_CFRelease(kAvcC); p_CFRelease(avccData);
    return err;
}

static OSStatus emit_buffer(H264Encoder *enc, void *frame, void *fmtDesc,
                            uint8_t *buf_malloced, size_t len, int is_keyframe,
                            CMTime pts, CMTime dur, unsigned long *infoFlagsOut) {
    void *blockBuf = NULL;
    OSStatus err = p_CMBlockBufferCreateWithMemoryBlock(
        *p_kCFAllocatorDefault, buf_malloced, len, *p_kCFAllocatorMalloc,
        NULL, 0, len, 0, &blockBuf);
    if (err != 0 || !blockBuf) { free(buf_malloced); return err ? err : -12902; }

    CMSampleTimingInfo timing = { dur, pts, pts };
    void *sbuf = NULL;
    err = p_CMSampleBufferCreate(
        *p_kCFAllocatorDefault, blockBuf, 1, NULL, NULL, fmtDesc,
        1, 1, &timing, 1, &len, &sbuf);
    p_CFRelease(blockBuf);
    if (err != 0 || !sbuf) return err ? err : -12902;

    CFArrayRef attArr = p_CMSampleBufferGetSampleAttachmentsArray(sbuf, 1);
    if (attArr && p_CFArrayGetCount(attArr) > 0) {
        CFMutableDictionaryRef dict = (CFMutableDictionaryRef)p_CFArrayGetValueAtIndex(attArr, 0);
        if (dict) p_CFDictionarySetValue(dict, *p_kCMSampleAttachmentKey_NotSync,
                                         is_keyframe ? *p_kCFBooleanFalse : *p_kCFBooleanTrue);
    }
    if (infoFlagsOut) *infoFlagsOut = 0;
    enc->frame_count++;
    err = p_VTEncoderSessionEmitEncodedFrame(enc->session, frame, 0, 0, sbuf);
    p_CFRelease(sbuf);
    return err;
}


static void close_bridge(H264Encoder *e) {
    if(e->fd>=0){close(e->fd);e->fd=-1;}
    if(e->stage){a.CFRelease(e->stage);e->stage=NULL;}
}
static int open_bridge(H264Encoder *e) {
    Hello *h=&e->hello;
    e->stage=make_surface(h->cw,h->ch,h->stride);
    if(!e->stage||describe(e->stage,h->cw,h->ch,h->stride,h->words,&h->alloc))return -1;
    h->surface=a.IOSurfaceGetID(e->stage);
    e->fd=socket(AF_UNIX,SOCK_STREAM,0);
    if(e->fd<0)return -1;
    socket_options(e->fd,5);
    struct sockaddr_un sa;socket_address(&sa);
    if(connect(e->fd,(struct sockaddr*)&sa,sizeof(sa)))return -1;
    Reply r;
    if(write_all(e->fd,h,sizeof(*h))||read_all(e->fd,&r,sizeof(r))||
       r.magic!=MAGIC||r.status||r.conf||r.bytes)return -1;
    h264log("[avetrial] hardware session ready %ux%u -> %ux%u stride=%u\n",h->w,h->h,h->cw,h->ch,h->stride);
    return 0;
}
static unsigned char lim(int v){return (unsigned char)(v<0?0:v>255?255:v);}
static void pad_row(uint8_t *d,unsigned n,unsigned stride,int uv){
    for(unsigned i=n;i<stride;i++)d[i]=d[n-(uv?2:1)+(uv?(i-n)%2:0)];
}
static int stage_frame(H264Encoder *e,void *pb) {
    Hello *h=&e->hello;
    unsigned w=h->w,height=h->h,stride=h->stride;
    if(p_CVPixelBufferGetWidth(pb)!=w||p_CVPixelBufferGetHeight(pb)!=height)return -1;
    uint32_t fmt=p_CVPixelBufferGetPixelFormatType(pb);
    if(fmt!=0x34323076u&&fmt!=0x34323066u&&fmt!=0x42475241u)return -2;
    if(p_CVPixelBufferLockBaseAddress(pb,1))return -3;
    int ok=0;
    if(a.IOSurfaceLock(e->stage,0,NULL))goto src_unlock;
    /* The staging allocation was already validated against the full legacy
     * records. Recheck the actual mapping after acquiring its write lock. */
    uint8_t *base=a.IOSurfaceGetBaseAddress(e->stage);
    uint8_t *dy=a.IOSurfaceGetBaseAddressOfPlane(e->stage,0);
    uint8_t *duv=a.IOSurfaceGetBaseAddressOfPlane(e->stage,1);
    if(!base||dy!=base||duv!=base+stride*h->ch||
       a.IOSurfaceGetAllocSize(e->stage)!=h->alloc||
       a.IOSurfaceGetBytesPerRowOfPlane(e->stage,0)!=stride||
       a.IOSurfaceGetBytesPerRowOfPlane(e->stage,1)!=stride)goto dst_unlock;
    if(fmt==0x42475241u){
        uint8_t *src=p_CVPixelBufferGetBaseAddress(pb);size_t sb=p_CVPixelBufferGetBytesPerRow(pb);
        if(!src||sb<w*4||p_CVPixelBufferGetPlaneCount(pb)!=0)goto dst_unlock;
        /* HD BT.709 limited-range conversion. Prefer direct NV12 when present. */
        for(unsigned y=0;y<height;y+=2){
            const uint8_t *r0=src+y*sb,*r1=r0+sb;
            uint8_t *y0=dy+y*stride,*y1=y0+stride,*uv=duv+(y/2)*stride;
            for(unsigned x=0;x<w;x+=2){
                unsigned b=0,g=0,r=0;
                for(unsigned j=0;j<2;j++)for(unsigned i=0;i<2;i++){
                    const uint8_t *p=(j?r1:r0)+(x+i)*4;
                    (j?y1:y0)[x+i]=lim(16+((47*p[2]+157*p[1]+16*p[0]+128)>>8));
                    b+=p[0];g+=p[1];r+=p[2];
                }
                uv[x]=lim(128+((-26*(int)r-87*(int)g+112*(int)b+512)>>10));
                uv[x+1]=lim(128+((112*(int)r-102*(int)g-10*(int)b+512)>>10));
            }
            pad_row(y0,w,stride,0);pad_row(y1,w,stride,0);pad_row(uv,w,stride,1);
        }
    }else{
        if(p_CVPixelBufferGetPlaneCount(pb)!=2)goto dst_unlock;
        for(unsigned j=0;j<2;j++){
            unsigned rows=j?height/2:height;
            uint8_t *d=j?duv:dy,*s=p_CVPixelBufferGetBaseAddressOfPlane(pb,j);
            size_t sb=p_CVPixelBufferGetBytesPerRowOfPlane(pb,j);
            if(!s||sb<w||p_CVPixelBufferGetWidthOfPlane(pb,j)!=(j?w/2:w)||
               p_CVPixelBufferGetHeightOfPlane(pb,j)<rows)goto dst_unlock;
            uint8_t table[256];
            if(fmt==0x34323066u)for(unsigned i=0;i<256;i++)table[i]=(uint8_t)(16+(i*(j?224:219)+127)/255);
            for(unsigned y=0;y<rows;y++){
                uint8_t *row=d+y*stride,*sr=s+y*sb;
                if(fmt==0x34323076u)memcpy(row,sr,w);
                else for(unsigned x=0;x<w;x++)row[x]=table[sr[x]];
                pad_row(row,w,stride,j);
            }
        }
    }
    for(unsigned y=height;y<h->ch;y++)memcpy(dy+y*stride,dy+(height-1)*stride,stride);
    for(unsigned y=height/2;y<h->ch/2;y++)memcpy(duv+y*stride,duv+(height/2-1)*stride,stride);
    ok=1;
dst_unlock:
    if(a.IOSurfaceUnlock(e->stage,0,NULL))ok=0;
src_unlock:
    if(p_CVPixelBufferUnlockBaseAddress(pb,1))ok=0;
    return ok?0:-4;
}
static void h264_finalize(void *obj) {
    H264Encoder *e=p_CMBaseObjectGetDerivedStorage(obj);
    if(!e||!e->initialized)return;
    h264log("[avetrial] Finalize frames=%u failed=%d\n",e->frame_count,e->failed);
    close_bridge(e);
    if(e->fmtDesc)p_CFRelease(e->fmtDesc);
    pthread_mutex_destroy(&e->mutex);
    e->initialized=0;
}
static CFStringRef h264_copy_debug_desc(void *obj){
    (void)obj;return p_CFStringCreateWithCString(*p_kCFAllocatorDefault,"SkeuSE AVE trial hardware encoder",0x08000100);
}
static OSStatus h264_copy_property(void *obj,CFStringRef key,CFAllocatorRef al,void *out){
    (void)obj;(void)key;(void)al;if(out)*(void**)out=NULL;return -12784;
}
static OSStatus h264_set_property(void *obj,CFStringRef key,const void *v){
    (void)obj;(void)key;(void)v;return 0;
}
static OSStatus h264_start_session(void *obj,void *session,CMVideoDimensions dim,CFAllocatorRef al){
    (void)al;
    H264Encoder *e=p_CMBaseObjectGetDerivedStorage(obj);
    if(!e||e->initialized||dim.width<16||dim.height<16||dim.width>1920||dim.height>1920||
       ((dim.width|dim.height)&1))return -12902;
    e->fd=-1;e->width=dim.width;e->height=dim.height;e->session=session;
    if(pthread_mutex_init(&e->mutex,NULL))return -12902;
    e->initialized=1;
    Hello *h=&e->hello;
    h->magic=MAGIC;h->w=dim.width;h->h=dim.height;
    h->cw=(h->w+15)&~15u;h->ch=(h->h+15)&~15u;h->stride=(h->cw+63)&~63u;
    CFMutableDictionaryRef attrs=p_CFDictionaryCreateMutable(*p_kCFAllocatorDefault,4,p_kCFTypeDictionaryKeyCallBacks,p_kCFTypeDictionaryValueCallBacks);
    if(!attrs)return -12902;
    uint32_t fmt=0x34323076u;
    CFNumberRef f=p_CFNumberCreate(*p_kCFAllocatorDefault,3,&fmt),
      w=p_CFNumberCreate(*p_kCFAllocatorDefault,3,&e->width),hh=p_CFNumberCreate(*p_kCFAllocatorDefault,3,&e->height);
    OSStatus err=-12902;
    if(f&&w&&hh){
        p_CFDictionarySetValue(attrs,*p_kCVPixelBufferPixelFormatTypeKey,f);
        p_CFDictionarySetValue(attrs,*p_kCVPixelBufferWidthKey,w);
        p_CFDictionarySetValue(attrs,*p_kCVPixelBufferHeightKey,hh);
        err=p_VTEncoderSessionSetPixelBufferAttributes(session,attrs);
    }
    if(f)p_CFRelease(f);if(w)p_CFRelease(w);if(hh)p_CFRelease(hh);p_CFRelease(attrs);
    h264log("[avetrial] StartSession %dx%d requested=420v attrs=%d\n",dim.width,dim.height,err);
    return err;
}
static OSStatus h264_encode_frame(void *obj,void *frame,void *pb,CMTime pts,CMTime dur,CFDictionaryRef props,unsigned long *flags){
    H264Encoder *e=p_CMBaseObjectGetDerivedStorage(obj);
    if(!e||!e->initialized||!pb)return -12902;
    pthread_mutex_lock(&e->mutex);
    OSStatus err=-12902;
    if(e->failed)goto out;
    if(e->fd<0&&open_bridge(e)){h264log("[avetrial] bridge open failed\n");goto fail;}
    uint32_t fmt=p_CVPixelBufferGetPixelFormatType(pb);
    if(e->frame_count==0)h264log("[avetrial] input=%08x %zux%zu\n",fmt,p_CVPixelBufferGetWidth(pb),p_CVPixelBufferGetHeight(pb));
    int stage=stage_frame(e,pb);
    if(stage){h264log("[avetrial] staging failed=%d fmt=%08x\n",stage,fmt);goto fail;}
    Request q={MAGIC,e->frame_count,pts.value,pts.timescale,0,dur.value,dur.timescale,0};
    if(props&&p_kVTEncodeFrameOptionKey_ForceKeyFrame&&
       p_CFDictionaryGetValue(props,*p_kVTEncodeFrameOptionKey_ForceKeyFrame)==*p_kCFBooleanTrue)q.force=1;
    if(!(dur.flags&1)){q.duration=1;q.duration_scale=30;}
    if(!(pts.flags&1)||q.timescale<=0){q.pts=e->frame_count;q.timescale=30;}
    Reply r;
    if(write_all(e->fd,&q,sizeof(q))||read_all(e->fd,&r,sizeof(r))){h264log("[avetrial] IPC failure\n");goto fail;}
    if(r.magic!=MAGIC||r.status||r.conf>MAX_CONF||!r.bytes||r.bytes>MAX_AU||r.key>1){
        h264log("[avetrial] invalid encoder result status=%d conf=%u bytes=%u\n",r.status,r.conf,r.bytes);goto fail;
    }
    if(r.conf){
        uint8_t avcc[MAX_CONF];
        if(e->fmtDesc||read_all(e->fd,avcc,r.conf)||make_fmt_desc_from_avcc(e,avcc,r.conf,&e->fmtDesc)||!e->fmtDesc){
            h264log("[avetrial] format description failed\n");goto fail;
        }
        h264log("[avetrial] avcC installed, %u bytes\n",r.conf);
    }
    if(!e->fmtDesc)goto fail;
    uint8_t *au=malloc(r.bytes);
    if(!au)goto fail;
    if(read_all(e->fd,au,r.bytes)){free(au);goto fail;}
    err=emit_buffer(e,frame,e->fmtDesc,au,r.bytes,r.key,pts,dur,flags);
    if(err)goto fail;
    if(e->frame_count==1||e->frame_count%30==0)
        h264log("[avetrial] EmitFrame %u compressed=%u input=%08x key=%u\n",e->frame_count,r.bytes,fmt,r.key);
    goto out;
fail:
    h264log("[avetrial] recording failed; no software substitution\n");
    close_bridge(e);e->failed=1;
    if(flags)*flags=0;
out:
    pthread_mutex_unlock(&e->mutex);
    return err;
}
static OSStatus h264_complete_frames(void *obj, CMTime untilPTS) { (void)obj; (void)untilPTS; return 0; }
static OSStatus h264_copy_supported_props(void *obj, CFDictionaryRef *outDict) {
    (void)obj;
    if (outDict) *outDict = p_CFDictionaryCreateMutable(*p_kCFAllocatorDefault, 0, p_kCFTypeDictionaryKeyCallBacks, p_kCFTypeDictionaryValueCallBacks);
    return 0;
}
static OSStatus h264_set_properties(void *obj, CFDictionaryRef props) { (void)obj; (void)props; return 0; }
static OSStatus h264_copy_serializable_props(void *obj, CFAllocatorRef alloc, CFDictionaryRef *outDict) {
    (void)obj;
    if (outDict) *outDict = p_CFDictionaryCreateMutable(alloc ? alloc : *p_kCFAllocatorDefault, 0, p_kCFTypeDictionaryKeyCallBacks, p_kCFTypeDictionaryValueCallBacks);
    return 0;
}

static const struct {
    size_t version; size_t storageSize; void *equal; void *copyFormattingDesc;
    void (*finalize)(void *); CFStringRef (*copyDebugDesc)(void *);
    OSStatus (*copyProperty)(void *, CFStringRef, CFAllocatorRef, void *);
    OSStatus (*setProperty)(void *, CFStringRef, const void *); void *reserved;
} kBaseClass = { 1, sizeof(H264Encoder), NULL, NULL, h264_finalize, h264_copy_debug_desc, h264_copy_property, h264_set_property, NULL };

static const struct {
    size_t version;
    OSStatus (*startSession)(void *, void *, CMVideoDimensions, CFAllocatorRef);
    OSStatus (*encodeFrame)(void *, void *, void *, CMTime, CMTime, CFDictionaryRef, unsigned long *);
    OSStatus (*completeFrames)(void *, CMTime);
    OSStatus (*copySupportedProps)(void *, CFDictionaryRef *);
    OSStatus (*setProperties)(void *, CFDictionaryRef);
    OSStatus (*copySerializableProps)(void *, CFAllocatorRef, CFDictionaryRef *);
} kEncClass = { 1, h264_start_session, h264_encode_frame, h264_complete_frames, h264_copy_supported_props, h264_set_properties, h264_copy_serializable_props };

static const struct { size_t version; const void *baseClass; const void *encClass; } kVTable = { 0, &kBaseClass, &kEncClass };

static OSStatus h264_create_instance(CMVideoCodecType codecType, CFAllocatorRef alloc, void **outEncoder) {
    if (codecType != 0x61766331u || !outEncoder) return -12902;
    *outEncoder = NULL;
    OSStatus err=p_CMDerivedObjectCreate(alloc, &kVTable, p_VTVideoEncoderGetClassID(), outEncoder);
    if(!err&&*outEncoder){H264Encoder *e=p_CMBaseObjectGetDerivedStorage(*outEncoder);if(e){memset(e,0,sizeof(*e));e->fd=-1;}}
    h264log("[avetrial] CreateInstance err=%d\n",err);return err;
}

__attribute__((visibility("default")))
void H264H2EncoderRegister(void) {
    if (resolve_symbols() != 0 || stage_resolve()) {h264log("[avetrial] registration symbol failure\n");return;}
    OSStatus err = p_VTRegisterVideoEncoder(0x61766331u, h264_create_instance);
    h264log("[avetrial] H264H2EncoderRegister -> %d\n", (int)err);
}
