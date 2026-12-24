/* SPDX-License-Identifier: GPL-2.0-or-later
 * Exact WK26 ARMv7 JSC page binding + bounded unmap compatibility.
 * Confirm true kernel rounding on an isolated mapping before applying guard.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <pthread.h>
#include <dlfcn.h>
#include <syslog.h>
#include <sys/mman.h>
#include <mach-o/dyld.h>
#include "se_wk26.h"
static const char log_file[]="/private/var/mobile/Library/Logs/skeuse_wk26_compat.log";
static const unsigned char uuid[16]={0xb9,0x50,0x65,0xb2,0xb1,0xa3,0x37,0x55,0x81,0x76,0x64,0xc4,0xed,0x9a,0x99,0x70};
static int (*real_unmap)(void*,size_t);
static unsigned *task_self;
static uintptr_t base=0;
static unsigned armed=0;
static unsigned rounds_outward=0,unmap_guard=0;
static void *(*real_map)(void*,size_t,int,int,int,off_t);
static int (*region)(unsigned,unsigned*,unsigned*,int,int*,unsigned*,unsigned*);
static int (*port_drop)(unsigned,unsigned);
static uintptr_t stub_base=0;
static volatile uint32_t jsc_page=16384;
static unsigned host_page=0,corrected=0;
static long sys_page=-1;
static int libc_page=-1;
static const unsigned char stub_uuid[16]={0xcf,0x50,0xff,0xfe,0x21,0xd3,0x37,0xe2,0x9f,0x03,0xc2,0x63,0x2d,0x5b,0x38,0x5d};
static const unsigned char getter[16]={0x4a,0xf2,0x94,0x10,0xc0,0xf2,0x32,0x00,0x78,0x44,0x00,0x68,0x00,0x68,0x70,0x47};
static const unsigned char aligner[22]={0x4e,0xf6,0xf6,0x51,0xc0,0xf2,0x31,0x01,0x79,0x44,0x09,0x68,0x09,0x68,0xc1,0xf1,0x00,0x08,0xa1,0xf1,0x01,0x0b};
static void report(const char *phase,const char *detail){
    int saved=errno;
    char line[512]; int n=snprintf(line,sizeof line,"MobileSafari WK26Compat-VM pid=%d %s %.370s\n",(int)getpid(),phase,detail);
    if(n>0 && n<(int)sizeof line){
        int fd=open(log_file,O_WRONLY|O_APPEND|O_CREAT,0600);
        if(fd>=0){(void)write(fd,line,(size_t)n);close(fd);}
        else syslog(LOG_NOTICE,"%s",line);
    }
    errno=saved;
}
static int unaligned(uintptr_t addr,size_t len){return ((addr|len)&0x3fff)!=0;}
/* Only complete native pages inside the originally requested range.
   Never convert malformed start/length/address-overflow requests to success.
   Return 0=pass, 1=clip, 2=retain partial boundary mapping (no full page). */
static int inward_unmap(uintptr_t a,size_t n,uintptr_t *out,size_t *len){
    *out=a;*len=n;
    if(!unmap_guard || !a || !n || (a&0xfff) || !unaligned(a,n))return 0;
    uint64_t aa=a,nn=n;
    if(aa>0xffffffffULL || nn>0xffffffffULL || aa+nn>0x100000000ULL)return 0;
    uint64_t lo=(aa+0x3fffULL)&~0x3fffULL,hi=(aa+nn)&~0x3fffULL;
    if(hi<=lo){*len=0;return 2;}
    *out=(uintptr_t)lo;*len=(size_t)(hi-lo);return 1;
}
static int compat_unmap(void *a,size_t n){
    uintptr_t next;size_t len;
    int how=inward_unmap((uintptr_t)a,n,&next,&len);
    if(how==2) return 0;
    return real_unmap((void*)next,len);
}
/* Query region coverage only; never dereference potentially unmapped data. */
static int prot_at(uintptr_t a){
    if(!region || !task_self)return -2;
    unsigned s=(unsigned)a,n=0,c=32,obj=0;int info[32]={0};
    int r=region(*task_self,&s,&n,10,info,&c,&obj);
    if(obj && port_drop)port_drop(*task_self,obj);
    if(r)return -3;
    if((uint64_t)s>a || a>=(uint64_t)s+n)return -1;
    return info[0];
}
static void test_unmap(void){
    if(!real_map || !real_unmap || !region || !task_self || sys_page!=16384 || libc_page!=16384 || host_page!=4096){
        report("selftest-refused","VM APIs or known runtime sizes unavailable");return;
    }
    void *p=real_map(NULL,0x10000,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANON,-1,0);
    if(p==MAP_FAILED){report("selftest-refused","private mmap failed");return;}
    uintptr_t a=(uintptr_t)p;
    if(a&0x3fff){real_unmap(p,0x10000);report("selftest-refused","mapping not 16K aligned");return;}
    uintptr_t q=a+0x4000;
    int before[4],after[4];
    for(unsigned i=0;i<4;i++)before[i]=prot_at(q+0x1000*i);
    char detail[160];
    snprintf(detail,sizeof detail,"addr=%08lx len=2000 subpages=%d,%d,%d,%d",
      (unsigned long)q,before[0],before[1],before[2],before[3]);
    report("selftest-before",detail);
    if(before[0]!=3 || before[1]!=3 || before[2]!=3 || before[3]!=3){
        real_unmap(p,0x10000);report("selftest-refused","unexpected initial coverage");return;
    }
    /* Start aligned, end not aligned. If it rounds outward, 8K beyond the
       request disappears. Never release the tested block a second time. */
    int r=real_unmap((void*)q,0x2000),e=errno;
    for(unsigned i=0;i<4;i++)after[i]=prot_at(q+0x1000*i);
    rounds_outward=(r==0 && after[0]==-1 && after[1]==-1 && after[2]==-1 && after[3]==-1);
    snprintf(detail,sizeof detail,"addr=%08lx len=2000 rc=%d errno=%d subpages=%d,%d,%d,%d rounds_outward=%u",
      (unsigned long)q,r,r?e:0,after[0],after[1],after[2],after[3],rounds_outward);
    report("selftest-after",detail);
    int x=real_unmap(p,0x4000),y=real_unmap((void*)(q+0x4000),0x8000);
    snprintf(detail,sizeof detail,"prefix_rc=%d suffix_rc=%d; tested block not reused",x,y);
    report("selftest-cleanup",detail);
}
struct spec{uint32_t slot,helper,word;uintptr_t real,replacement;};
static int install(uintptr_t b,struct spec *s,unsigned n){
    for(unsigned i=0;i<n;i++){
        volatile uint32_t *p=(volatile uint32_t *)(b+s[i].slot);
        uint32_t v=*p;
        if(!s[i].real || *(uint32_t *)(b+s[i].helper)!=0xe59fc000 ||
           *(uint32_t *)(b+s[i].helper+8)!=s[i].word ||
           (v!=(uint32_t)s[i].real && (v&~1u)!=(uint32_t)(b+s[i].helper))){
            char line[120];snprintf(line,sizeof line,"slot=%x value=%x expected=%x or lazy-helper",s[i].slot,v,(unsigned)s[i].real);
            report("refused-import",line);return 0;
        }
    }
    for(unsigned i=0;i<n;i++)*(volatile uint32_t *)(b+s[i].slot)=(uint32_t)s[i].replacement;
    for(unsigned i=0;i<n;i++)if(*(volatile uint32_t *)(b+s[i].slot)!=(uint32_t)s[i].replacement)return 0;
    return 1;
}
static void query_sizes(void){
    long (*sc)(int)=(long(*)(int))dlsym(RTLD_DEFAULT,"sysconf");
    int (*gp)(void)=(int(*)(void))dlsym(RTLD_DEFAULT,"getpagesize");
    unsigned (*host)(void)=(unsigned(*)(void))dlsym(RTLD_DEFAULT,"mach_host_self");
    int (*hp)(unsigned,unsigned*)=(int(*)(unsigned,unsigned*))dlsym(RTLD_DEFAULT,"host_page_size");
    int (*drop)(unsigned,unsigned)=(int(*)(unsigned,unsigned))dlsym(RTLD_DEFAULT,"mach_port_deallocate");
    if(sc)sys_page=sc(_SC_PAGESIZE);
    if(gp)libc_page=gp();
    int rc=-1;
    if(host && hp){
        unsigned h=host();if(h)rc=hp(h,&host_page);
        if(h && drop && task_self)drop(*task_self,h);
        if(rc)host_page=0;
    }
    char detail[120];snprintf(detail,sizeof detail,"host=%u rc=%d sysconf=%ld getpagesize=%d",host_page,rc,sys_page,libc_page);
    report("sizes",detail);
}
/* The exact JSC nonlazy pointer imports this Stubs data word. Only this
   one pointer changes, before JSC initializes. Other images see 4096. */
static unsigned patch_binding(uintptr_t b,uintptr_t sb){
    if(!sb){report("refused-page","validated Stubs not mapped");return 0;}
    if(memcmp((void*)(b+0xbcdf04),getter,sizeof getter) || memcmp((void*)(b+0xbd92a2),aligner,sizeof aligner)){
        report("refused-page","unexpected allocator code fingerprints");return 0;
    }
    volatile uint32_t *slot=(volatile uint32_t*)(b+0xef80a4);
    unsigned old=*(volatile uint32_t*)(sb+0x25ab4);
    unsigned cache=*(volatile uint32_t*)(b+0xf2d7a0);
    if(*slot!=(uint32_t)(sb+0x25ab4) || old!=4096 || cache!=0){
        report("refused-page","unexpected binding, stub value or initialized cache");return 0;
    }
    if(host_page!=4096 || sys_page!=16384 || libc_page!=16384 || jsc_page!=16384){
        report("refused-page","runtime sizes differ from measured SE configuration");return 0;
    }
    *slot=(uint32_t)(uintptr_t)&jsc_page;
    if(*slot!=(uint32_t)(uintptr_t)&jsc_page){report("refused-page","binding readback failed");return 0;}
    report("page","redirected JSC only: effective=16384, exported stub remains 4096");
    return 1;
}
static void page_snapshot(void){
    if(!base || !armed)return;
    uint32_t got=*(volatile uint32_t*)(base+0xef80a4);
    unsigned stub=stub_base?*(volatile uint32_t*)(stub_base+0x25ab4):0;
    unsigned is_private=got==(uint32_t)(uintptr_t)&jsc_page;
    unsigned is_stub=stub_base && got==(uint32_t)(stub_base+0x25ab4);
    unsigned value=is_private?jsc_page:is_stub?stub:0;
    unsigned cache=*(volatile uint32_t*)(base+0xf2d7a0);
    char detail[160];snprintf(detail,sizeof detail,"corrected=%u effective=%u stub=%u bound_private=%u bound_stub=%u bmalloc_cached=%u",
        corrected,value,stub,is_private,is_stub,cache);
    report("page-readback",detail);
}
static void image(const struct mach_header *mh,intptr_t slide){
    if(armed)return;
    const uint32_t *h=(const uint32_t *)(const void *)mh;
    if(h[0]!=0xfeedfaceu || h[1]!=12 || h[4]>256 || h[5]>0x4000)return;
    const unsigned char *p=(const unsigned char*)mh+28,*end=p+h[5];unsigned match=0,data=0,stubmatch=0,stubdata=0;
    for(unsigned i=0;i<h[4];i++){
        if((size_t)(end-p)<8)return;
        const uint32_t *c=(const uint32_t *)(const void*)p;
        unsigned size=c[1];if(size<8 || (size&3) || size>(size_t)(end-p))return;
        if(c[0]==0x1b && size==24){match=!memcmp(p+8,uuid,16);stubmatch=!memcmp(p+8,stub_uuid,16);}
        if(c[0]==1 && size>=56 && !memcmp(p+8,"__DATA\0",7) && (c[11]&2)){
            if(c[6]==0xef8000 && c[7]==0x44000)data=1;
            if(c[6]==0x24000 && c[7]==0x1c000 && c[9]==0x4000)stubdata=1;
        }
        p+=size;
    }
    if(stubmatch){
        if(stubdata && (uintptr_t)mh==(uintptr_t)slide)stub_base=(uintptr_t)mh;
        else report("refused-page","unexpected Stubs image layout");
        return;
    }
    if(!match)return;
    if(!data || (uintptr_t)mh!=(uintptr_t)slide){report("refused","unexpected image layout");return;}
    struct spec spec={0xefbb5c,0xe1dcb0,0x29c1,(uintptr_t)real_unmap,(uintptr_t)compat_unmap};
    base=(uintptr_t)mh;
    /* The other VM imports were trace-only in the trial. Leave them alone.
       Install the exact munmap slot first, still pass-through until the
       validated page binding has been redirected. */
    if(!install(base,&spec,1)){report("refused","JSC munmap import does not match");return;}
    corrected=patch_binding(base,stub_base);
    unmap_guard=corrected && rounds_outward;
    if(!unmap_guard){report("refused-unmap","page binding not confirmed; munmap remains pass-through");return;}
    armed=1;report("ready","JSC page=16384; inward munmap enabled");
    page_snapshot();
}
int se_wk26_vm_ready(void){
    if(!armed || !corrected || !unmap_guard || !base || !stub_base)return 0;
    page_snapshot();
    unsigned cache=*(volatile uint32_t*)(base+0xf2d7a0);
    if(*(volatile uint32_t*)(base+0xef80a4)!=(uint32_t)(uintptr_t)&jsc_page ||
       *(volatile uint32_t*)(base+0xefbb5c)!=(uint32_t)(uintptr_t)compat_unmap ||
       *(volatile uint32_t*)(stub_base+0x25ab4)!=4096 || (cache!=0 && cache!=16384)){
        report("post-load-refused","binding or munmap slot changed after WK26 load");return 0;
    }
    report("post-load-ready","JSC page binding and munmap slot verified");
    return 1;
}
int se_wk26_vm_start(void){
    static int started;
    if(started)return started==1;
    started=-1;
    const char *p=getprogname();if(!p || strcmp(p,"MobileSafari"))return 0;
#define LOAD(p,n) p=(__typeof__(p))dlsym(RTLD_DEFAULT,n)
    LOAD(real_unmap,"munmap");LOAD(task_self,"mach_task_self_");LOAD(real_map,"mmap");LOAD(region,"vm_region");LOAD(port_drop,"mach_port_deallocate");
#undef LOAD
    for(unsigned i=0;i<_dyld_image_count();i++){
        const char *path=_dyld_get_image_name(i);
        if(path && (strstr(path,"/var/wkd/JavaScriptCore.framework/JavaScriptCore") || strstr(path,"/var/wkd/libWK26Stubs.dylib"))){
            report("refused","engine already mapped");return 0;
        }
    }
    report("start","integrated JSC compatibility v3");
    query_sizes();
    test_unmap();
    if(!rounds_outward){report("refused","VM selftest did not confirm measured SE behavior");return 0;}
    _dyld_register_func_for_add_image(image);
    started=1;
    return 1;
}
