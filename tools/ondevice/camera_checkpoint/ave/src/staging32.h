/* GPL-2.0-or-later. AI-assisted SkeuSE diagnostic.
 * Create and hold a synthetic aligned surface in native iOS 6 userland,
 * verify its complete kernel-translated plane records against public APIs,
 * and pass only the surface ID and metadata to the temporary arm64 child.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dlfcn.h>
#include <unistd.h>
#include <sys/wait.h>
typedef void *Obj;
typedef const void *CF;
static struct {
    CF *kCFAllocatorDefault,*kCFBooleanTrue;
    const void *dk,*dv,*ac;
    Obj (*CFDictionaryCreateMutable)(CF,long,const void*,const void*);
    void (*CFDictionarySetValue)(Obj,CF,CF);
    CF (*CFNumberCreate)(CF,int,const void*);
    Obj (*CFArrayCreateMutable)(CF,long,const void*);
    void (*CFArrayAppendValue)(Obj,CF);
    void (*CFRelease)(CF);
    Obj (*IOSurfaceCreate)(CF);
    uint32_t (*IOSurfaceGetID)(Obj);
    size_t (*IOSurfaceGetWidth)(Obj);
    size_t (*IOSurfaceGetHeight)(Obj);
    size_t (*IOSurfaceGetAllocSize)(Obj);
    uint32_t (*IOSurfaceGetPixelFormat)(Obj);
    size_t (*IOSurfaceGetPlaneCount)(Obj);
    void *(*IOSurfaceGetBaseAddress)(Obj);
    void *(*IOSurfaceGetBaseAddressOfPlane)(Obj,size_t);
    size_t (*IOSurfaceGetWidthOfPlane)(Obj,size_t);
    size_t (*IOSurfaceGetHeightOfPlane)(Obj,size_t);
    size_t (*IOSurfaceGetBytesPerRowOfPlane)(Obj,size_t);
    size_t (*IOSurfaceGetBytesPerElementOfPlane)(Obj,size_t);
    CF *kIOSurfaceWidth,*kIOSurfaceHeight,*kIOSurfacePixelFormat,*kIOSurfaceAllocSize;
    CF *kIOSurfacePlaneInfo,*kIOSurfaceIsGlobal;
    CF *kIOSurfacePlaneWidth,*kIOSurfacePlaneHeight,*kIOSurfacePlaneOffset,*kIOSurfacePlaneSize;
    CF *kIOSurfacePlaneBytesPerRow,*kIOSurfacePlaneBytesPerElement;
    int (*IOSurfaceLock)(Obj,uint32_t,uint32_t*);
    int (*IOSurfaceUnlock)(Obj,uint32_t,uint32_t*);
} a;
#define LOAD(h,n) do { a.n=dlsym(h,#n); if(!a.n){printf("32-bit missing %s\n",#n);return 1;} } while(0)
static int stage_resolve(void) {
    void *cf=dlopen("/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation",RTLD_NOW);
    void *io=dlopen("/System/Library/PrivateFrameworks/IOSurface.framework/IOSurface",RTLD_NOW);
    if(!cf||!io){printf("32-bit dlopen failed: %s\n",dlerror());return 1;}
    LOAD(cf,kCFAllocatorDefault);LOAD(cf,kCFBooleanTrue);
    a.dk=dlsym(cf,"kCFTypeDictionaryKeyCallBacks");a.dv=dlsym(cf,"kCFTypeDictionaryValueCallBacks");
    a.ac=dlsym(cf,"kCFTypeArrayCallBacks");
    if(!a.dk||!a.dv||!a.ac)return 1;
    LOAD(cf,CFDictionaryCreateMutable);LOAD(cf,CFDictionarySetValue);LOAD(cf,CFNumberCreate);
    LOAD(cf,CFArrayCreateMutable);LOAD(cf,CFArrayAppendValue);LOAD(cf,CFRelease);
    LOAD(io,IOSurfaceLock);LOAD(io,IOSurfaceUnlock);LOAD(io,IOSurfaceCreate);LOAD(io,IOSurfaceGetID);LOAD(io,IOSurfaceGetWidth);
    LOAD(io,IOSurfaceGetHeight);LOAD(io,IOSurfaceGetAllocSize);LOAD(io,IOSurfaceGetPixelFormat);
    LOAD(io,IOSurfaceGetPlaneCount);LOAD(io,IOSurfaceGetBaseAddress);LOAD(io,IOSurfaceGetBaseAddressOfPlane);
    LOAD(io,IOSurfaceGetWidthOfPlane);LOAD(io,IOSurfaceGetHeightOfPlane);
    LOAD(io,IOSurfaceGetBytesPerRowOfPlane);LOAD(io,IOSurfaceGetBytesPerElementOfPlane);
    LOAD(io,kIOSurfaceWidth);LOAD(io,kIOSurfaceHeight);LOAD(io,kIOSurfacePixelFormat);
    LOAD(io,kIOSurfaceAllocSize);LOAD(io,kIOSurfacePlaneInfo);LOAD(io,kIOSurfaceIsGlobal);
    LOAD(io,kIOSurfacePlaneWidth);LOAD(io,kIOSurfacePlaneHeight);LOAD(io,kIOSurfacePlaneOffset);
    LOAD(io,kIOSurfacePlaneSize);LOAD(io,kIOSurfacePlaneBytesPerRow);LOAD(io,kIOSurfacePlaneBytesPerElement);
    return 0;
}
static int num(Obj d,CF *key,uint32_t v) {
    if(!d||!key||!*key)return 0;
    CF n=a.CFNumberCreate(*a.kCFAllocatorDefault,3,&v);
    if(!n)return 0;
    a.CFDictionarySetValue(d,*key,n);a.CFRelease(n);return 1;
}
static Obj make_surface(uint32_t w,uint32_t h,uint32_t stride) {
    Obj planes=a.CFArrayCreateMutable(*a.kCFAllocatorDefault,2,a.ac);
    Obj props=a.CFDictionaryCreateMutable(*a.kCFAllocatorDefault,6,a.dk,a.dv),surface=NULL;
    if(!planes||!props)goto done;
    for(unsigned j=0;j<2;j++) {
        Obj p=a.CFDictionaryCreateMutable(*a.kCFAllocatorDefault,6,a.dk,a.dv);
        if(!p)goto done;
        int ok=num(p,a.kIOSurfacePlaneWidth,j?w/2:w)&&num(p,a.kIOSurfacePlaneHeight,j?h/2:h)
            &&num(p,a.kIOSurfacePlaneBytesPerRow,stride)&&num(p,a.kIOSurfacePlaneBytesPerElement,j?2:1)
            &&num(p,a.kIOSurfacePlaneOffset,j?stride*h:0)&&num(p,a.kIOSurfacePlaneSize,stride*(j?h/2:h));
        if(ok)a.CFArrayAppendValue(planes,p);
        a.CFRelease(p);if(!ok)goto done;
    }
    if(!num(props,a.kIOSurfaceWidth,w)||!num(props,a.kIOSurfaceHeight,h)
       ||!num(props,a.kIOSurfacePixelFormat,0x34323076u)||!num(props,a.kIOSurfaceAllocSize,stride*h+stride*(h/2)))goto done;
    a.CFDictionarySetValue(props,*a.kIOSurfacePlaneInfo,planes);
    a.CFDictionarySetValue(props,*a.kIOSurfaceIsGlobal,*a.kCFBooleanTrue);
    surface=a.IOSurfaceCreate(props);
done:
    if(planes)a.CFRelease(planes);
    if(props)a.CFRelease(props);
    return surface;
}
static uint32_t *task;
static int (*read32)(uint32_t,uintptr_t,uint32_t,uintptr_t,uint32_t*);
static int (*read64)(uint32_t,uint64_t,uint64_t,uint64_t,uint64_t*);
static int read_self(uintptr_t address,void *out,size_t n) {
    uint32_t got=0; uint64_t got64=0;
    if(!task||!*task||!address)return 0;
    if(read32&&!read32(*task,address,(uint32_t)n,(uintptr_t)out,&got)&&got==n)return 1;
    return read64&&!read64(*task,address,n,(uintptr_t)out,&got64)&&got64==n;
}
static uint32_t u32(const uint8_t *p){uint32_t v;memcpy(&v,p,4);return v;}
static int describe(Obj surf,uint32_t w,uint32_t h,uint32_t stride,uint32_t native[14],uint32_t *allocation) {
    if(a.IOSurfaceGetPlaneCount(surf)!=2||a.IOSurfaceGetPixelFormat(surf)!=0x34323076u||
       a.IOSurfaceGetWidth(surf)!=w||a.IOSurfaceGetHeight(surf)!=h)return 1;
    task=dlsym(RTLD_DEFAULT,"mach_task_self_");
    read32=dlsym(RTLD_DEFAULT,"vm_read_overwrite");
    read64=dlsym(RTLD_DEFAULT,"mach_vm_read_overwrite");
    /* iOS 6 client pointer at object+8 and mapping at client+8, as in
     * SkeuSE's existing skeuse_iosurface_align.c. Plane table follows
     * result header at +0x50; refuse to use it unless getters agree. */
    uint32_t client=0;uint8_t info[0xa0];
    if(!read_self((uintptr_t)surf+8,&client,4)||!client||!read_self(client,info,sizeof(info))) {
        puts("32-bit client metadata read failed");return 1;
    }
    uintptr_t map=u32(info+8);
    size_t alloc=a.IOSurfaceGetAllocSize(surf);
    uint32_t top=u32(info+0x2c);
    printf("32-bit surface id=%u client=%p mapping=%p topOffset=%u alloc=%zu\n",
        a.IOSurfaceGetID(surf),(void*)(uintptr_t)client,(void*)map,top,alloc);
    if(!map||!alloc||alloc>64u*1024u*1024u||map>UINTPTR_MAX-alloc||top>=alloc||
       (uintptr_t)a.IOSurfaceGetBaseAddress(surf)!=map+top||top!=0)return 1;
    const uint8_t *raw=info+0x50;
    printf("32-bit raw records:");for(unsigned i=0;i<20;i++)printf(" %08x",u32(raw+4*i));puts("");
    if(u32(raw)!=u32(raw+40)||u32(raw+4)!=u32(raw+44)||u32(raw+36)||u32(raw+76)){
        puts("32-bit legacy record layout mismatch");return 1;
    }
    for(unsigned j=0;j<2;j++) {
        uint32_t pw=j?w/2:w,ph=j?h/2:h,off=j?stride*h:0,sz=stride*ph;
        const uint8_t *r=raw+j*40+8;
        uintptr_t ptr=(uintptr_t)a.IOSurfaceGetBaseAddressOfPlane(surf,j);
        size_t sw=a.IOSurfaceGetWidthOfPlane(surf,j),sh=a.IOSurfaceGetHeightOfPlane(surf,j);
        size_t sb=a.IOSurfaceGetBytesPerRowOfPlane(surf,j),se=a.IOSurfaceGetBytesPerElementOfPlane(surf,j);
        printf("32-bit plane %u: %zux%zu stride=%zu elem=%zu base=%p record offset=%u size=%u\n",
               j,sw,sh,sb,se,(void*)ptr,u32(r+12),u32(r+20));
        if(sw!=pw||sh!=ph||sb!=stride||se!=(j?2u:1u)||ptr!=map+off||(ptr&63)||
           u32(r)!=pw||u32(r+4)!=ph||u32(r+12)!=off||u32(r+16)!=stride||
           u32(r+20)!=sz||(u32(r+24)&0xffff)!=(j?2u:1u)||off>=alloc||sz>alloc-off) {
            puts("32-bit getters and explicit geometry/records disagree");return 1;
        }
        memcpy(&native[7*j],r,28);
    }
    *allocation=(uint32_t)alloc;return 0;
}
