/* GPL-2.0-or-later. AI-assisted, device-specific proof of concept.
 * Restore the native iOS 10 plane records for ONE probe-owned IOSurface
 * client. Never patch code, kernel memory, another process, or an external
 * surface. All offsets derived from the user's arm64 cache disassembly.
 */
typedef struct {
    uintptr_t client, mapping;
    size_t alloc;
    uint32_t width[2], height[2], offset[2], stride[2];
    uint16_t element[2];
} PlaneRepair;
static uint32_t *self_port;
static int (*self_read)(uint32_t,uint64_t,uint64_t,uint64_t,uint64_t*);
static int (*self_write)(uint32_t,uint64_t,uintptr_t,uint32_t);

static int read_own(uintptr_t p,void *out,size_t n) {
    uint64_t got=0;
    return self_read && self_port && p && !self_read(*self_port,p,n,(uintptr_t)out,&got) && got==n;
}
static uint32_t get32(const uint8_t *p) {uint32_t v;memcpy(&v,p,4);return v;}
static uint16_t get16(const uint8_t *p) {uint16_t v;memcpy(&v,p,2);return v;}
static uint64_t get64(const uint8_t *p) {uint64_t v;memcpy(&v,p,8);return v;}

static int reject_repair(const char *why) {
    printf("Plane repair refused: %s\n",why);return 1;
}
static int surface_matches(Obj surf,const PlaneRepair *p,int verbose) {
    if(!surf)return 0;
    size_t count=a.IOSurfaceGetPlaneCount(surf),alloc=a.IOSurfaceGetAllocSize(surf);
    if(count!=2||alloc!=p->alloc) {
        if(verbose)printf("IOSurface unexpected count=%zu alloc=%zu expected alloc=%zu\n",count,alloc,p->alloc);
        return 0;
    }
    int ok=1;
    for(size_t j=0;j<2;j++) {
        uintptr_t addr=(uintptr_t)a.IOSurfaceGetBaseAddressOfPlane(surf,j);
        size_t w=a.IOSurfaceGetWidthOfPlane(surf,j),h=a.IOSurfaceGetHeightOfPlane(surf,j);
        size_t stride=a.IOSurfaceGetBytesPerRowOfPlane(surf,j),elem=a.IOSurfaceGetBytesPerElementOfPlane(surf,j);
        if(verbose)printf("IOSurface plane %zu: %zux%zu stride=%zu elem=%zu base=%p\n",j,w,h,stride,elem,(void*)addr);
        if(addr!=p->mapping+p->offset[j]||w!=p->width[j]||h!=p->height[j]||
           stride!=p->stride[j]||elem!=p->element[j])ok=0;
    }
    return ok;
}

/* The kernel p28 cave emits 40 bytes: [8B legacy field][28B iOS10
 * descriptor][4B padding]. The native client getters index 28 bytes
 * starting at client+0xa0, and the map pointer is client+0x58.
 * Validate the runtime wrapper's exact image offsets and instructions,
 * resolve its private ivar offset using the same global as the wrapper,
 * and additionally cross-check every native getter against the raw
 * currently-misinterpreted fields before permitting a local heap write. */
static int repair_owned_surface(Obj surf,int w,int h,PlaneRepair *p,const uint32_t native_words[14],uint32_t expected_alloc) {
    if(!surf||w<=0||h<=0||(w&1)||(h&1)||a.IOSurfaceGetPlaneCount(surf)!=2||
       a.IOSurfaceGetWidth(surf)!=(size_t)w||a.IOSurfaceGetHeight(surf)!=(size_t)h)
        return reject_repair("requires a new two-plane NV12 surface with exact dimensions");
    self_port=dlsym(RTLD_DEFAULT,"mach_task_self_");
    self_read=dlsym(RTLD_DEFAULT,"mach_vm_read_overwrite");
    self_write=dlsym(RTLD_DEFAULT,"mach_vm_write");
    if(!self_port||!self_read||!self_write||!*self_port)return reject_repair("self Mach VM APIs unavailable");

    Dl_info img;
    const uintptr_t basefn=(uintptr_t)a.IOSurfaceGetBaseAddress;
    const uintptr_t planefn=(uintptr_t)a.IOSurfaceGetBaseAddressOfPlane;
    if(!dladdr((void*)basefn,&img)||!img.dli_fname||!img.dli_fbase||
       strcmp(img.dli_fname,"/System/Library/PrivateFrameworks/IOSurface.framework/IOSurface")||
       basefn!=(uintptr_t)img.dli_fbase+0x68d8||
       planefn!=(uintptr_t)img.dli_fbase+0x6ab4||
       (uintptr_t)a.IOSurfaceGetBytesPerRowOfPlane!=(uintptr_t)img.dli_fbase+0x6a34)
        return reject_repair("IOSurface wrapper addresses differ from inspected build");

    /* Verify the seven-instruction public wrapper. The PC-relative ADRP
     * delta was observed in the uploaded report: 140375 pages. */
    const uint32_t adrp=0x90000008u|((140375u&3u)<<29)|((140375u>>2)<<5);
    uint32_t code[7]={0};
    if(!read_own(basefn,code,sizeof(code))||
       code[0]!=0xb40000c0u||code[1]!=adrp||
       code[2]!=0x91026108u||code[3]!=0xb9800108u||
       code[4]!=0xf8686800u||
       code[5]!=(0x14000000u|((uint32_t)((0x1832afa98LL-0x1832b38ecLL)/4)&0x03ffffffu))
       ||code[6]!=0xd2800000u) {
        printf("Wrapper signature:");for(unsigned i=0;i<7;i++)printf(" %08x",code[i]);puts("");
        return reject_repair("unrecognized wrapper instructions");
    }
    // Derive the runtime global from the wrapper itself, preserving ASLR.
    uintptr_t ivar_global=((basefn+4)&~(uintptr_t)0xfff)+(uintptr_t)140375*4096+0x98;
    int32_t ivar=0;
    uint64_t cp=0;
    if(!read_own(ivar_global,&ivar,sizeof(ivar))||ivar<8||ivar>128||(ivar&7)||
       !read_own((uintptr_t)surf+(unsigned)ivar,&cp,sizeof(cp))||!cp||(cp&7))
        return reject_repair("unable to validate IOSurface client pointer");
    p->client=(uintptr_t)cp;
    uint8_t info[0xa0+56];
    if(!read_own(p->client,info,sizeof(info)))return reject_repair("cannot read owned client");
    p->mapping=(uintptr_t)get64(info+0x58);
    p->alloc=a.IOSurfaceGetAllocSize(surf);
    if(p->alloc!=expected_alloc)return reject_repair("allocation differs between iOS 6 and iOS 10 clients");
    uint32_t offset0=get32(info+0x7c);
    printf("Client=%p ivar=%d map=%p topOffset=%u alloc=%zu count=%u\n",(void*)p->client,
           ivar,(void*)p->mapping,offset0,p->alloc,get32(info+0x88));
    if(!p->mapping||p->alloc<1||p->alloc>64u*1024u*1024u||
       p->mapping>UINTPTR_MAX-p->alloc||offset0>=p->alloc||
       (uintptr_t)a.IOSurfaceGetBaseAddress(surf)!=p->mapping+offset0||
       get32(info+0x88)!=2)
        return reject_repair("client geometry disagrees with public API");

    uint8_t *raw=info+0xa0;
    printf("Raw plane descriptor words:");
    for(unsigned i=0;i<14;i++)printf(" %08x",get32(raw+i*4));
    puts("");
    // Validate the actual code's 28-byte interpretation (addresses only,
    // never dereference a bad pixel pointer).
    for(size_t j=0;j<2;j++) {
        const uint8_t *r=raw+28*j;
        if(a.IOSurfaceGetWidthOfPlane(surf,j)!=get32(r)||
           a.IOSurfaceGetHeightOfPlane(surf,j)!=get32(r+4)||
           a.IOSurfaceGetBytesPerRowOfPlane(surf,j)!=get32(r+16)||
           a.IOSurfaceGetBytesPerElementOfPlane(surf,j)!=get16(r+24)||
           (uintptr_t)a.IOSurfaceGetBaseAddressOfPlane(surf,j)!=p->mapping+get32(r+12))
            return reject_repair("raw record does not match inspected native getters");
    }
    /* The arm64 client retained only 56 bytes of the 80-byte legacy
     * plane table. Cross-check its intact portion with the complete
     * records obtained independently by the 32-bit creator. */
    const uint8_t *native=(const uint8_t*)native_words;
    for(size_t j=0;j<2;j++) {
        const uint8_t *r=native+28*j;
        p->width[j]=get32(r);p->height[j]=get32(r+4);
        p->offset[j]=get32(r+12);p->stride[j]=get32(r+16);p->element[j]=get16(r+24);
        printf("Verified imported plane %zu: %ux%u offset=%u stride=%u elem=%u\n",
               j,p->width[j],p->height[j],p->offset[j],p->stride[j],p->element[j]);
        if(p->width[j]!=(uint32_t)(j?w/2:w)||p->height[j]!=(uint32_t)(j?h/2:h)||
           p->element[j]!=(j?2:1)||p->stride[j]<(uint32_t)w||
           (p->stride[j]&63)||p->offset[j]>=p->alloc||get32(r+20)!=(uint64_t)p->stride[j]*p->height[j]||
           (p->mapping+p->offset[j])&63||
           (uint64_t)p->stride[j]*p->height[j]>p->alloc-p->offset[j])
            return reject_repair("decoded plane is not a bounded, aligned NV12 plane");
    }
    if((uint64_t)p->offset[0]+(uint64_t)p->stride[0]*p->height[0]>p->offset[1])
        return reject_repair("decoded planes overlap");
    if(!memcmp(raw,native,56)&&surface_matches(surf,p,1)) {
        puts("Client already has validated native descriptors");return 0;
    }
    if(get64(raw)!=get64(raw+40)||get32(raw+36)||
       memcmp(raw+8,native,28)||memcmp(raw+48,native+28,8))
        return reject_repair("retained legacy data disagrees with verified 32-bit descriptors");

    // A single self-task write of the two compact records. No kernel or
    // shared-cache writes. The backing pixels and allocation are unchanged.
    int status=self_write(*self_port,p->client+0xa0,(uintptr_t)native,56);
    printf("Self-task plane repack: status=%d\n",status);
    if(status)return reject_repair("self write failed");
    if(!surface_matches(surf,p,1)) {
        // Best effort restore, if the immediate validation failed.
        printf("Restoring original records: %d\n",
               self_write(*self_port,p->client+0xa0,(uintptr_t)raw,56));
        return reject_repair("repacked metadata did not validate");
    }
    puts("Native 28-byte plane records validated");
    return 0;
}

/* CoreVideo can hold a distinct local IOSurface object for the same
 * kernel ID. Never identify it by its pointer alone, or trust a new
 * mapping until its own exact descriptors have been checked. */
static void report_cv(Obj pb,const char *when) {
    Obj actual=a.CVPixelBufferGetIOSurface(pb);
    printf("CV %s: pb=%p surface=%p id=%u %zux%zu fmt=0x%08x planes=%zu dataSize=%zu\n",
           when,pb,actual,actual?a.IOSurfaceGetID(actual):0,
           a.CVPixelBufferGetWidth(pb),a.CVPixelBufferGetHeight(pb),
           a.CVPixelBufferGetPixelFormatType(pb),a.CVPixelBufferGetPlaneCount(pb),
           a.CVPixelBufferGetDataSize(pb));
}
static int ensure_cv_surface(Obj pb,Obj *surf,PlaneRepair *p,int w,int h,
                             uint32_t id,const uint32_t words[14],uint32_t alloc,
                             const char *when) {
    Obj actual=a.CVPixelBufferGetIOSurface(pb);
    if(!actual||a.IOSurfaceGetID(actual)!=id) {
        printf("CV %s: unexpected backing IOSurface %p (expected ID %u)\n",when,actual,id);
        return 0;
    }
    if(actual==*surf&&surface_matches(actual,p,0))return 1;
    printf("CV %s: %s; revalidating local client\n",when,actual!=*surf?"distinct wrapper of same surface ID":"metadata changed");
    PlaneRepair next={0};
    if(repair_owned_surface(actual,w,h,&next,words,alloc))return 0;
    *surf=actual;*p=next;return 1;
}
static int check_cv_locked(Obj pb,Obj *surf,PlaneRepair *p,int w,int h,int verbose,
                           uint32_t id,const uint32_t words[14],uint32_t alloc) {
    if(verbose)report_cv(pb,"locked");
    int surface_ok=ensure_cv_surface(pb,surf,p,w,h,id,words,alloc,"locked");
    size_t count=a.CVPixelBufferGetPlaneCount(pb);
    size_t width=a.CVPixelBufferGetWidth(pb),height=a.CVPixelBufferGetHeight(pb);
    uint32_t fmt=a.CVPixelBufferGetPixelFormatType(pb);
    int geometry_ok=count==2&&width==(size_t)w&&height==(size_t)h&&fmt==0x34323076u;
    if(!geometry_ok)printf("CV geometry mismatch: count=%zu %zux%zu fmt=0x%08x; expected 2 %dx%d 420v\n",count,width,height,fmt,w,h);
    if(!surface_ok)puts("CV surface metadata failed validation");
    if(!surface_ok||!geometry_ok)return 0;
    int ok=1;
    for(size_t j=0;j<2;j++) {
        uintptr_t base=(uintptr_t)a.CVPixelBufferGetBaseAddressOfPlane(pb,j);
        size_t pw=a.CVPixelBufferGetWidthOfPlane(pb,j),ph=a.CVPixelBufferGetHeightOfPlane(pb,j);
        size_t stride=a.CVPixelBufferGetBytesPerRowOfPlane(pb,j);
        int same=base==p->mapping+p->offset[j]&&pw==p->width[j]&&ph==p->height[j]&&stride==p->stride[j];
        if(verbose||!same)printf("CV plane %zu: %zux%zu stride=%zu base=%p expected %ux%u stride=%u base=%p %s\n",
                            j,pw,ph,stride,(void*)base,p->width[j],p->height[j],p->stride[j],
                            (void*)(p->mapping+p->offset[j]),same?"OK":"MISMATCH");
        if(!same)ok=0;
    }
    return ok;
}
static int check_cv_layout(Obj pb,Obj *surf,PlaneRepair *p,int w,int h,
                           uint32_t id,const uint32_t words[14],uint32_t alloc) {
    report_cv(pb,"before lock");
    if(!ensure_cv_surface(pb,surf,p,w,h,id,words,alloc,"before lock"))return 0;
    OSStatus err=a.CVPixelBufferLockBaseAddress(pb,0);
    printf("CV validation lock: %d\n",err);
    if(err)return -1;
    int ok=check_cv_locked(pb,surf,p,w,h,1,id,words,alloc);
    err=a.CVPixelBufferUnlockBaseAddress(pb,0);
    printf("CV validation unlock: %d\n",err);
    if(err)return -1;
    if(!ensure_cv_surface(pb,surf,p,w,h,id,words,alloc,"after unlock"))return 0;
    printf("CV layout validation: %s\n",ok?"PASS":"FAIL");
    return ok;
}
