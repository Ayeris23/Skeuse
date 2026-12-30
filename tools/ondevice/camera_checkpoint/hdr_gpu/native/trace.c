/* SPDX-License-Identifier: GPL-2.0-or-later
 * AI-assisted native packed-luma framebuffer compatibility adapter.
 * Only the verified HDR output repurpose operation is redirected.
 * No changes to original shader, uniforms, exposure processing or UV plane.
 */
#ifdef __linux__
#define _GNU_SOURCE
#endif
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <dlfcn.h>
#include <unistd.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdlib.h>

#define ROOT "/Library/SkeuSEHDRNative-v1"
#define ENABLE ROOT "/enabled"
#define LOG ROOT "/trace.log"
#define HDR_PATH "/System/Library/VideoProcessors/HDR.videoprocessor"
#define GL_PATH "/System/Library/Frameworks/OpenGLES.framework/OpenGLES"
#define BIND "texImageIOSurface:target:internalFormat:width:height:format:type:plane:invert:"
#define BIND_ENCODING "c44@0:4^{__IOSurface=}8I12I16I20I24I28I32I36c40"
#define BIND_IMP_OFFSET 0x623eu
#define LOAD_SEL "loadBuffer:repurpose:inTextureUnit:uniformName:interpolation:planeIndex:usingProgram:isFrameBuffer:"
#define LOAD_ENCODING "i40@0:4^{__IOSurface=}8^{?=Iii}12i16r*20i24I28I32c36"
#define LOAD_OFFSET 0x4604u
#define RENDER_SEL "renderProgram:viewportOrigX:viewportOrigY:viewportWidth:viewportHeight:"
#define RENDER_ENCODING "i28@0:4I8i12i16i20i24"
#define RENDER_OFFSET 0x4a0cu
typedef void *Obj;
typedef unsigned U;
typedef signed char B;
typedef B (*Bind)(Obj,Obj,Obj,U,U,U,U,U,U,U,B);
static Bind original;
typedef int (*LoadBuffer)(Obj,Obj,Obj,const void*,int,const char*,int,U,U,B);
typedef int (*Render)(Obj,Obj,U,int,int,int,int);
static LoadBuffer original_load;
static Render original_render;
static U roles_installed;
static volatile U fix_ready;
static pthread_key_t fix_key;
static volatile U fix_thread_count;
static int fix_key_ready;
static struct {
 Obj (*CFDictionaryCreateMutable)(Obj,long,const void*,const void*);
 void (*CFDictionarySetValue)(Obj,Obj,Obj);
 Obj (*CFNumberCreate)(Obj,int,const void*);
 Obj (*CFRetain)(Obj);
 void (*CFRelease)(Obj);
 Obj (*IOSurfaceCreate)(Obj);
 int (*IOSurfaceLock)(Obj,U,U*),(*IOSurfaceUnlock)(Obj,U,U*);
 Obj keys[6];
 const void *dk,*dv;
 Obj (*msg0)(Obj,Obj);
 Obj context_class,current_sel;
 void (*glFinish)(void);
 void (*glGetIntegerv)(U,int*);
 void (*glGetFramebufferAttachmentParameteriv)(U,U,U,int*);
 U (*glCheckFramebufferStatus)(U);
} x;
typedef struct {
 Obj owner,source,backing,context;
 Obj active_source;
 U program,active_program,w,h,backing_w,backing_h;
 U texture;
 int active,pending;
} Packed;


static int logfd=-1;
static U tries,post_tries,installed,hdr_seen;
static volatile U poll_pending, polling_done;
static Obj poll_queue;
static struct {
 Obj (*objc_getClass)(const char *);
 Obj (*sel_registerName)(const char *);
 Obj (*class_getInstanceMethod)(Obj,Obj);
 void *(*method_getImplementation)(Obj);
 void *(*method_setImplementation)(Obj,void *);
 const char *(*method_getTypeEncoding)(Obj);
 U (*method_getNumberOfArguments)(Obj);
 U (*IOSurfaceGetID)(Obj),(*IOSurfaceGetPixelFormat)(Obj);
 size_t (*IOSurfaceGetWidth)(Obj),(*IOSurfaceGetHeight)(Obj),(*IOSurfaceGetAllocSize)(Obj),(*IOSurfaceGetPlaneCount)(Obj);
 size_t (*IOSurfaceGetBytesPerRow)(Obj),(*IOSurfaceGetBytesPerElement)(Obj);
 size_t (*IOSurfaceGetWidthOfPlane)(Obj,size_t),(*IOSurfaceGetHeightOfPlane)(Obj,size_t);
 size_t (*IOSurfaceGetBytesPerRowOfPlane)(Obj,size_t),(*IOSurfaceGetBytesPerElementOfPlane)(Obj,size_t);
 void *(*IOSurfaceGetBaseAddress)(Obj),*(*IOSurfaceGetBaseAddressOfPlane)(Obj,size_t);
 uint64_t (*mach_absolute_time)(void);
 uint64_t (*dispatch_time)(uint64_t,int64_t);
 void *(*dispatch_get_global_queue)(long,unsigned long);
 void (*dispatch_after_f)(uint64_t,void*,void*,void(*)(void*));
 void *(*dispatch_queue_create)(const char *,void *);
 void (*register_image)(void (*)(const void *,intptr_t));
 U (*image_count)(void);
 const char *(*image_name)(U);
 const void *(*image_header)(U);
} a;

static void logline(const char *fmt,...) {
 if(logfd<0||access(ENABLE,F_OK))return;
 char line[1024];int n=snprintf(line,sizeof(line),"[hdrgpu-native-v1] pid=%d ticks=%llu ",getpid(),
    a.mach_absolute_time?(unsigned long long)a.mach_absolute_time():0ull);
 if(n<0||n>=(int)sizeof(line)-2)return;
 va_list var;va_start(var,fmt);int m=vsnprintf(line+n,sizeof(line)-(size_t)n-1,fmt,var);va_end(var);
 if(m<0)return;
 size_t end=(size_t)n+(size_t)m;if(end>=sizeof(line)-1)end=sizeof(line)-2;
 line[end++]='\n';
 (void)write(logfd,line,end);
}
static uint32_t word32(const unsigned char *p){uint32_t v;memcpy(&v,p,4);return v;}
/* Parse only this known, dyld-provided 32-bit Mach header and bounded commands. */
static int hdr_uuid(const void *header) {
 static const unsigned char expected[16]={0x93,0xdb,0x8c,0x3c,0x7c,0x9e,0x30,0xa0,0xa9,0x68,0xc3,0xc9,0x0e,0xa9,0xd0,0x8d};
 if(!header)return 0;
 const unsigned char *p=header;
 if(word32(p)!=0xfeedfaceu||word32(p+4)!=12||((word32(p+8)&0xffffff)!=11))return 0;
 U n=word32(p+16),size=word32(p+20);
 if(!n||n>256||size>65536||size<8)return 0;
 size_t at=0;p+=28;
 for(U i=0;i<n;i++){
  if(at>size||size-at<8)return 0;
  U cmd=word32(p+at),len=word32(p+at+4);
  if(len<8||len>size-at)return 0;
  if(cmd==0x1bu)return len>=24&&!memcmp(p+at+8,expected,16);
  at+=len;
 }
 return 0;
}
static int from_hdr(const void *caller,U *offset) {
 Dl_info info;
 uintptr_t pc=(uintptr_t)caller&~(uintptr_t)1;
 if(!dladdr((const void*)pc,&info)||!info.dli_fname||strcmp(info.dli_fname,HDR_PATH)||
    !info.dli_fbase||pc<(uintptr_t)info.dli_fbase||pc-(uintptr_t)info.dli_fbase>0x11000u||
    !hdr_uuid(info.dli_fbase))return 0;
 *offset=(U)(pc-(uintptr_t)info.dli_fbase);
 return 1;
}

/* Bounds/metadata checks mirror the passing synthetic probe. All coordinates
 * are logical bytes, not the ambiguous top-level stride of a planar surface. */
static int dimensions(Obj s,U w,U h) {
 if(!s||w<4||h<8||w>2016||h>3024||(h&1))return 0;
 return a.IOSurfaceGetPixelFormat(s)==0x34323066u&&a.IOSurfaceGetPlaneCount(s)==2&&
  a.IOSurfaceGetWidth(s)==2*w&&a.IOSurfaceGetHeight(s)==h&&
  a.IOSurfaceGetWidthOfPlane(s,0)==2*w&&a.IOSurfaceGetHeightOfPlane(s,0)==h&&
  a.IOSurfaceGetBytesPerElementOfPlane(s,0)==1&&
  a.IOSurfaceGetWidthOfPlane(s,1)==w&&a.IOSurfaceGetHeightOfPlane(s,1)==h/2&&
  a.IOSurfaceGetBytesPerElementOfPlane(s,1)==2;
}
static int backing_layout(Obj b,U w,U h) {
 return b&&a.IOSurfaceGetWidth(b)==w&&a.IOSurfaceGetHeight(b)==h&&
  a.IOSurfaceGetPlaneCount(b)==0&&a.IOSurfaceGetBytesPerElement(b)==2&&
  a.IOSurfaceGetPixelFormat(b)==0x32433038u&&
  a.IOSurfaceGetBytesPerRow(b)>=2*w&&a.IOSurfaceGetBytesPerRow(b)<=a.IOSurfaceGetAllocSize(b)/h;
}
static int copy_rows_count(Obj s,Obj b,U w,U h,int back,U *changed) {
 if(changed)*changed=0;
 /* Caller synchronizes GL first. Keep locks in a consistent source/backing order. */
 U sl=back?0:1,bl=back?1:0;
 if(x.IOSurfaceLock(s,sl,NULL))return 0;
 if(x.IOSurfaceLock(b,bl,NULL)){x.IOSurfaceUnlock(s,sl,NULL);return 0;}
 int ok=dimensions(s,w,h)&&backing_layout(b,w,h);
 if(ok){
  size_t alloc=a.IOSurfaceGetAllocSize(s),stride=a.IOSurfaceGetBytesPerRowOfPlane(s,0),
   uvstride=a.IOSurfaceGetBytesPerRowOfPlane(s,1),packedstride=a.IOSurfaceGetBytesPerRow(b);
  uintptr_t base=(uintptr_t)a.IOSurfaceGetBaseAddress(s),y=(uintptr_t)a.IOSurfaceGetBaseAddressOfPlane(s,0),
   uv=(uintptr_t)a.IOSurfaceGetBaseAddressOfPlane(s,1),p=(uintptr_t)a.IOSurfaceGetBaseAddress(b);
  if(!base||!p||!alloc||alloc>UINTPTR_MAX-base||y<base||uv<base||y-base>=alloc||
     uv-base>=alloc||y>uv||stride<2*w||uvstride<2*w||
     stride>(uv-y)/h||uvstride>(alloc-(uv-base))/(h/2)||
     a.IOSurfaceGetAllocSize(b)>UINTPTR_MAX-p)ok=0;
  if(ok)for(U j=0;j<h;j++){
   void *yr=(void*)(y+(size_t)j*stride),*pr=(void*)(p+(size_t)j*packedstride);
   if(back){if(changed&&memcmp(yr,pr,2*w))(*changed)++;memcpy(yr,pr,2*w);}else memcpy(pr,yr,2*w);
  }
 }
 if(x.IOSurfaceUnlock(b,bl,NULL))ok=0;
 if(x.IOSurfaceUnlock(s,sl,NULL))ok=0;
 return ok;
}
static int copy_rows(Obj s,Obj b,U w,U h,int back){return copy_rows_count(s,b,w,h,back,NULL);}
static Obj allocate_backing(U w,U h) {
 const int stride=(2*w+63)&~63;
 int vals[]={ (int)w,(int)h,2,stride,stride*(int)h,0x32433038 };
 Obj d=x.CFDictionaryCreateMutable(NULL,6,x.dk,x.dv);
 if(!d)return NULL;
 int ok=1;
 for(U i=0;i<6;i++){
  Obj n=x.CFNumberCreate(NULL,3,&vals[i]);if(!n){ok=0;break;}
  x.CFDictionarySetValue(d,x.keys[i],n);x.CFRelease(n);
 }
 Obj b=ok?x.IOSurfaceCreate(d):NULL;
 x.CFRelease(d);
 if(b&&!backing_layout(b,w,h)){x.CFRelease(b);return NULL;}
 return b;
}
static void clear_pending(Packed *p) {
 if(p->source)x.CFRelease(p->source);
 p->source=NULL;p->context=NULL;p->owner=NULL;p->pending=0;p->texture=0;
}
static void destroy_state(void *v) {
 Packed *p=v;if(!p)return;
 clear_pending(p);
 if(p->backing)x.CFRelease(p->backing);
 free(p);__sync_sub_and_fetch(&fix_thread_count,1);
}
static Packed *get_state(int create) {
 if(!fix_key_ready)return NULL;
 Packed *p=pthread_getspecific(fix_key);
 if(p||!create)return p;
 if(__sync_add_and_fetch(&fix_thread_count,1)>4){__sync_sub_and_fetch(&fix_thread_count,1);return NULL;}
 p=calloc(1,sizeof(*p));
 if(!p||pthread_setspecific(fix_key,p)){free(p);__sync_sub_and_fetch(&fix_thread_count,1);return NULL;}
 return p;
}
static Obj current_context(void) {return x.msg0(x.context_class,x.current_sel);}
static int target_attached(Packed *p) {
 if(current_context()!=p->context)return 0;
 int fbo=0,type=0,name=0;
 x.glGetIntegerv(0x8ca6,&fbo); /* GL_FRAMEBUFFER_BINDING */
 if(!fbo||x.glCheckFramebufferStatus(0x8d40)!=0x8cd5)return 0;
 x.glGetFramebufferAttachmentParameteriv(0x8d40,0x8ce0,0x8cd0,&type);
 if(type!=0x1702)return 0; /* GL_TEXTURE */
 x.glGetFramebufferAttachmentParameteriv(0x8d40,0x8ce0,0x8cd1,&name);
 if((U)name!=p->texture)return 0;
 return 1;
}
/* Return true only for the exact failed, verified packed output role.
 * Original GL state and the native load path are otherwise unchanged. */
static B substitute(Packed *p,Obj self,Obj cmd,Obj surf,U target,U internal,U w,U h,U format,U type,U plane,B invert) {
 if(!p||!p->active||p->pending||p->active_source!=surf||target!=0xde1||internal!=0x8227||
    format!=0x8227||type!=0x1401||plane!=0||invert||!dimensions(surf,w,h)||current_context()!=self)return 0;
 int texture=0;x.glGetIntegerv(0x8069,&texture); /* GL_TEXTURE_BINDING_2D */
 if(!texture)return 0;
 Obj b=p->backing;
 int fresh=!b||p->backing_w!=w||p->backing_h!=h;
 if(fresh)b=allocate_backing(w,h);
 if(!b){logline("FIX_REFUSED allocation %ux%u",w,h);return 0;}
 /* Prefill existing luma, so an uncovered fragment preserves the original
  * value. In the observed path the viewport is the entire packed plane. */
 x.glFinish();
 if(!copy_rows(surf,b,w,h,0)){
  logline("FIX_REFUSED prefill sid=%u",a.IOSurfaceGetID(surf));if(fresh)x.CFRelease(b);return 0;
 }
 Obj held=x.CFRetain(surf);if(!held){if(fresh)x.CFRelease(b);return 0;}
 B result=original(self,cmd,b,target,internal,w,h,format,type,0,invert);
 if(!result){logline("FIX_REFUSED replacement EAGL binding sid=%u",a.IOSurfaceGetID(b));x.CFRelease(held);if(fresh)x.CFRelease(b);return 0;}
 if(fresh){
  if(p->backing)x.CFRelease(p->backing);
  p->backing=b;p->backing_w=w;p->backing_h=h;
 }
 p->source=held;p->context=self;p->w=w;p->h=h;p->program=p->active_program;
 p->texture=(U)texture;p->pending=1;
 return result;
}
/* The verified EAGL ABI is preserved; only the exact scoped output surface
 * can be replaced. The native implementation binds the compatible backing. */
__attribute__((noinline))
static B traced_bind(Obj self,Obj cmd,Obj surf,U target,U internal,U w,U h,U format,U type,U plane,B invert) {
 U off=0;
 if(access(ENABLE,F_OK)||!from_hdr(__builtin_return_address(0),&off))
  return original(self,cmd,surf,target,internal,w,h,format,type,plane,invert);
 if(fix_ready&&off==0x4912u){
  B result=substitute(get_state(0),self,cmd,surf,target,internal,w,h,format,type,plane,invert);
  if(result)return result;
 }
 return original(self,cmd,surf,target,internal,w,h,format,type,plane,invert);
}

/* Role wrappers observe the exact verified ObjC methods. Do not dereference
 * the private repurpose descriptor or uniform name; record their addresses. */

static int traced_load(Obj self,Obj cmd,Obj surf,const void *repurpose,int unit,const char *name,int interpolation,U plane,U program,B framebuffer) {
 Packed *p=get_state(0);
 int enabled=fix_ready&&!access(ENABLE,F_OK);
 int candidate=enabled&&framebuffer==1&&repurpose&&unit==0&&plane==0&&surf&&a.IOSurfaceGetPixelFormat(surf)==0x34323066u;
 if(candidate&&!p){p=get_state(1);if(!p)logline("FIX_REFUSED thread state limit/allocation");}
 if(p&&p->pending&&framebuffer&&!p->active){
  logline("FIX_ABANDON target replaced before matching render");clear_pending(p);
 }
 int scoped=candidate&&p&&!p->active&&!p->pending;
 if(scoped){
  p->active=1;p->active_source=surf;p->active_program=program;p->owner=self;
 }
 int result=original_load(self,cmd,surf,repurpose,unit,name,interpolation,plane,program,framebuffer);
 if(scoped){
  p->active=0;p->active_source=NULL;
  if(!p->pending||result!=0){clear_pending(p);}
 }
 return result;
}
static int traced_render(Obj self,Obj cmd,U program,int vx,int vy,int w,int h) {
 Packed *p=get_state(0);
 if(!p||!p->pending)return original_render(self,cmd,program,vx,vy,w,h);
 int match=p->owner==self&&p->program==program&&vx==0&&vy==0&&w==(int)p->w&&h==(int)p->h;
 int attached=match&&target_attached(p);
 int result=original_render(self,cmd,program,vx,vy,w,h);
 int copied=0;
 if(attached&&result==0&&current_context()==p->context){
  x.glFinish();
  copied=copy_rows(p->source,p->backing,p->w,p->h,1);
 }
 logline("FIX_RENDER_END sid=%u result=%d copyback=%d bytes=%u",
   a.IOSurfaceGetID(p->source),result,copied,copied?2*p->w*p->h:0);
 /* The substituted target is not the requested output until copied back. */
 if(!copied && !result)result=-1;
 clear_pending(p);
 return result;
}
static Obj checked_role_method(Obj cls,const char *sel,const char *encoding,U count,U offset,void **out) {
 Obj m=a.class_getInstanceMethod(cls,a.sel_registerName(sel));
 if(!m){logline("ROLE_REFUSED missing selector=%s",sel);return NULL;}
 const char *enc=a.method_getTypeEncoding(m);void *imp=a.method_getImplementation(m);U off=0;
 if(!enc||strcmp(enc,encoding)||a.method_getNumberOfArguments(m)!=count||!from_hdr(imp,&off)||off!=offset){
  logline("ROLE_REFUSED selector=%s enc=%s imp=%p offset=0x%x",sel,enc?enc:"?",imp,off);return NULL;
 }
 *out=imp;return m;
}

static int gl_origin(const void *fn) {
 Dl_info info;
 return fn&&dladdr((void*)((uintptr_t)fn&~(uintptr_t)1),&info)&&info.dli_fname&&!strcmp(info.dli_fname,GL_PATH);
}
static int resolve_fix(void) {
 #define XF(n) do{x.n=dlsym(RTLD_DEFAULT,#n);if(!x.n){logline("FIX_REFUSED missing %s",#n);return 0;}}while(0)
 XF(CFDictionaryCreateMutable);XF(CFDictionarySetValue);XF(CFNumberCreate);XF(CFRetain);XF(CFRelease);
 XF(IOSurfaceCreate);XF(IOSurfaceLock);XF(IOSurfaceUnlock);
 #undef XF
 /* GL_PATH was already verified for the native EAGL implementation.
  * Obtain the same loaded image's exported functions, never the sidecar. */
 void *gl=dlopen(GL_PATH,RTLD_LAZY|RTLD_LOCAL);
 if(!gl){logline("FIX_REFUSED GL image handle");return 0;}
 #define XG(n) do{x.n=dlsym(gl,#n);if(!x.n){logline("FIX_REFUSED missing %s",#n);return 0;}}while(0)
 XG(glFinish);XG(glGetIntegerv);XG(glGetFramebufferAttachmentParameteriv);XG(glCheckFramebufferStatus);
 #undef XG
 if(!gl_origin(x.glFinish)||!gl_origin(x.glGetIntegerv)||!gl_origin(x.glGetFramebufferAttachmentParameteriv)||!gl_origin(x.glCheckFramebufferStatus)){
  logline("FIX_REFUSED GL symbol provenance");return 0;
 }
 x.msg0=dlsym(RTLD_DEFAULT,"objc_msgSend");x.context_class=a.objc_getClass("EAGLContext");x.current_sel=a.sel_registerName("currentContext");
 x.dk=dlsym(RTLD_DEFAULT,"kCFTypeDictionaryKeyCallBacks");x.dv=dlsym(RTLD_DEFAULT,"kCFTypeDictionaryValueCallBacks");
 if(!x.msg0||!x.context_class||!x.current_sel||!x.dk||!x.dv){logline("FIX_REFUSED ObjC/CF symbols");return 0;}
 const char *keys[]={"kIOSurfaceWidth","kIOSurfaceHeight","kIOSurfaceBytesPerElement","kIOSurfaceBytesPerRow","kIOSurfaceAllocSize","kIOSurfacePixelFormat"};
 for(U i=0;i<6;i++){
  Obj *p=dlsym(RTLD_DEFAULT,keys[i]);
  if(!p||!*p){logline("FIX_REFUSED missing %s",keys[i]);return 0;}
  x.keys[i]=*p;
 }
 if(!fix_key_ready){
  if(pthread_key_create(&fix_key,destroy_state)){logline("FIX_REFUSED pthread state");return 0;}
  fix_key_ready=1;
 }
 return 1;
}
static void install_roles(void) {
 if(roles_installed)return;
 Obj cls=a.objc_getClass("EGLBase");
 if(!cls)return; /* Class may not be loaded yet. */
 roles_installed=1;
 void *lp=NULL,*rp=NULL;
 Obj lm=checked_role_method(cls,LOAD_SEL,LOAD_ENCODING,10,LOAD_OFFSET,&lp);
 Obj rm=checked_role_method(cls,RENDER_SEL,RENDER_ENCODING,7,RENDER_OFFSET,&rp);
 if(!lm||!rm||!resolve_fix())return;
 original_load=(LoadBuffer)lp;original_render=(Render)rp;__sync_synchronize();
 void *old=a.method_setImplementation(lm,(void*)traced_load);
 if(old!=lp){a.method_setImplementation(lm,old);logline("ROLE_REFUSED concurrent load replacement");return;}
 old=a.method_setImplementation(rm,(void*)traced_render);
 if(old!=rp){a.method_setImplementation(rm,old);a.method_setImplementation(lm,lp);logline("ROLE_REFUSED concurrent render replacement");return;}
 __sync_synchronize();fix_ready=1;
 logline("FIX_INSTALLED load_offset=0x%x render_offset=0x%x",LOAD_OFFSET,RENDER_OFFSET);
}
#define LOAD(n) do { a.n=dlsym(RTLD_DEFAULT,#n);if(!a.n)return 0; } while(0)
static int resolve(void) {
 LOAD(objc_getClass);LOAD(sel_registerName);LOAD(class_getInstanceMethod);LOAD(method_getImplementation);
 LOAD(method_setImplementation);LOAD(method_getTypeEncoding);LOAD(method_getNumberOfArguments);
 LOAD(IOSurfaceGetID);LOAD(IOSurfaceGetPixelFormat);LOAD(IOSurfaceGetWidth);LOAD(IOSurfaceGetHeight);
 LOAD(IOSurfaceGetAllocSize);LOAD(IOSurfaceGetPlaneCount);LOAD(IOSurfaceGetBytesPerRow);LOAD(IOSurfaceGetBytesPerElement);
 LOAD(IOSurfaceGetWidthOfPlane);LOAD(IOSurfaceGetHeightOfPlane);LOAD(IOSurfaceGetBytesPerRowOfPlane);
 LOAD(IOSurfaceGetBytesPerElementOfPlane);LOAD(IOSurfaceGetBaseAddress);LOAD(IOSurfaceGetBaseAddressOfPlane);
 return 1;
}
#undef LOAD
static void poll(void *unused);
static void later(int64_t ns) {
 if(polling_done||!__sync_bool_compare_and_swap(&poll_pending,0,1))return;
 a.dispatch_after_f(a.dispatch_time(0,ns),poll_queue,NULL,poll);
}
/* dyld calls this with its loader lock held. Schedule work only; do not
 * resolve symbols, inspect image names, or install hooks inside the callback.
 * A serial dispatch queue prevents concurrent hook installation. */
static void image_added(const void *header,intptr_t slide) {
 (void)header;(void)slide;
 later(250000000);
}
static void check_hdr_image(void) {
 if(hdr_seen||!a.image_count||!a.image_name||!a.image_header)return;
 U n=a.image_count();if(n>4096)n=4096;
 for(U j=0;j<n;j++){
  const char *p=a.image_name(j);
  if(p&&!strcmp(p,HDR_PATH)){
   hdr_seen=1;logline("HDR image seen header=%p uuid_match=%d",a.image_header(j),hdr_uuid(a.image_header(j)));break;
  }
 }
}
static void poll(void *unused) {
 (void)unused;
 __sync_lock_release(&poll_pending);
 if(polling_done||access(ENABLE,F_OK))return;
 check_hdr_image();
 if(installed){
  install_roles();
  /* Poll briefly even after initial EAGL hook, until HDR class is registered. */
  if(roles_installed){polling_done=1;return;}
  if(++post_tries<=360)later(250000000);
  else if(!a.register_image)later(5000000000);
  return;
 }
 ++tries;
 if(!resolve()){if(tries<=240||!a.register_image)later(tries<=240?500000000:5000000000);return;}
 Obj cls=a.objc_getClass("EAGLContext"),method=cls?a.class_getInstanceMethod(cls,a.sel_registerName(BIND)):NULL;
 if(!method){if(tries<=240||!a.register_image)later(tries<=240?500000000:5000000000);return;}
 const char *enc=a.method_getTypeEncoding(method);
 void *imp=a.method_getImplementation(method);Dl_info info;
 if(!enc||strcmp(enc,BIND_ENCODING)||a.method_getNumberOfArguments(method)!=11||
    !imp||!dladdr((const void*)((uintptr_t)imp&~(uintptr_t)1),&info)||!info.dli_fname||
    strcmp(info.dli_fname,GL_PATH)||!info.dli_fbase||
    ((uintptr_t)imp&~(uintptr_t)1)!=(uintptr_t)info.dli_fbase+BIND_IMP_OFFSET){
  logline("REFUSED EAGL method provenance/ABI differs enc=%s imp=%p",enc?enc:"?",imp);polling_done=1;return;
 }
 original=(Bind)imp;__sync_synchronize();
 void *old=a.method_setImplementation(method,(void*)traced_bind);
 if(old!=imp){
  /* Another hook changed the method between inspection and exchange.
   * Restore the implementation just displaced; do not chain guesses. */
  a.method_setImplementation(method,old);
  logline("REFUSED concurrent method replacement old=%p expected=%p",old,imp);polling_done=1;return;
 }
 installed=1;logline("INSTALLED bind imp=%p image=%s offset=0x%x encoding=%s",imp,info.dli_fname,BIND_IMP_OFFSET,enc);
 install_roles();
 if(!roles_installed)later(250000000);else polling_done=1;
}
__attribute__((constructor))
static void initialize(void) {
 const char *(*prog)(void)=dlsym(RTLD_DEFAULT,"getprogname");
 if(!prog||!prog()||strcmp(prog(),"mediaserverd")||access(ENABLE,F_OK))return;
 logfd=open(LOG,O_WRONLY|O_APPEND);
 if(logfd>=0 && fcntl(logfd,F_SETFD,FD_CLOEXEC)<0){close(logfd);logfd=-1;}
 a.mach_absolute_time=dlsym(RTLD_DEFAULT,"mach_absolute_time");
 a.dispatch_time=dlsym(RTLD_DEFAULT,"dispatch_time");
 a.dispatch_get_global_queue=dlsym(RTLD_DEFAULT,"dispatch_get_global_queue");
 a.dispatch_after_f=dlsym(RTLD_DEFAULT,"dispatch_after_f");
 a.dispatch_queue_create=dlsym(RTLD_DEFAULT,"dispatch_queue_create");
 a.register_image=dlsym(RTLD_DEFAULT,"_dyld_register_func_for_add_image");
 a.image_count=dlsym(RTLD_DEFAULT,"_dyld_image_count");
 a.image_name=dlsym(RTLD_DEFAULT,"_dyld_get_image_name");
 a.image_header=dlsym(RTLD_DEFAULT,"_dyld_get_image_header");
 logline("constructor; PID=%d uid=%u",getpid(),(U)getuid());
 if(!a.dispatch_time||!a.dispatch_queue_create||!a.dispatch_after_f){logline("REFUSED dispatch unavailable");return;}
 poll_queue=a.dispatch_queue_create("com.skeuse.hdr-compat",NULL);
 if(!poll_queue){logline("REFUSED dispatch queue");return;}
 if(a.register_image)a.register_image(image_added);
 later(250000000);
}
