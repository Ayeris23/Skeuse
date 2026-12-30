/* SPDX-License-Identifier: GPL-2.0-or-later
 * Host-only checks for actual guarded routing, row copy, viewport and framebuffer
 * validation. Graphics and IOSurface functions are substituted with mocks. */
#include "trace.c"
#include <assert.h>
typedef struct {size_t w,h,stride,uvstride,offset,n,alloc;U fmt,id,refs;unsigned char *bytes;} Fake;
static Fake *f(Obj o){return o;}
static size_t wid(Obj o){return f(o)->w;}
static size_t hei(Obj o){return f(o)->h;}
static size_t str(Obj o){return f(o)->stride;}
static size_t elem(Obj o){return f(o)->n?1:2;}
static size_t npl(Obj o){return f(o)->n;}
static size_t alloc(Obj o){return f(o)->alloc;}
static U fmt(Obj o){return f(o)->fmt;}
static U sid(Obj o){return f(o)->id;}
static void *base(Obj o){return f(o)->bytes;}
static size_t pw(Obj o,size_t i){return i?wid(o)/2:wid(o);}
static size_t ph(Obj o,size_t i){return i?hei(o)/2:hei(o);}
static size_t ps(Obj o,size_t i){return i?f(o)->uvstride:str(o);}
static size_t pe(Obj o,size_t i){(void)o;return i?2:1;}
static void *pb(Obj o,size_t i){return f(o)->bytes+f(o)->offset+(i?str(o)*hei(o):0);}
static int lockok(Obj o,U mode,U* seed){(void)o;(void)mode;(void)seed;return 0;}
static Obj retain(Obj o){f(o)->refs++;return o;}
static void release(Obj o){assert(f(o)->refs>0);f(o)->refs--;}
static int context, renderer;
static Obj ctx=&context;
static Obj getctx(Obj cls,Obj sel){(void)cls;(void)sel;return ctx;}
static int finish_calls,bind_calls,render_calls,attachment=21,bind_ok=1;
static Obj bound;
static void finish(void){finish_calls++;}
static void getint(U key,int *out){*out=key==0x8069?21:3;}
static U status(U target){assert(target==0x8d40);return 0x8cd5;}
static void getattachment(U target,U color,U key,int *out){
 assert(target==0x8d40&&color==0x8ce0);*out=key==0x8cd0?0x1702:attachment;
}
static B bind_mock(Obj self,Obj cmd,Obj s,U target,U internal,U w,U h,U format,U type,U plane,B invert){
 (void)cmd;assert(self==ctx&&target==0xde1&&internal==0x8227&&format==0x8227&&type==0x1401&&plane==0&&!invert);
 assert(w==wid(s)&&h==hei(s));bind_calls++;bound=s;return (B)bind_ok;
}
static int render_mock(Obj self,Obj cmd,U prog,int vx,int vy,int w,int h){
 (void)self;(void)cmd;(void)prog;(void)vx;(void)vy;(void)w;(void)h;
 render_calls++;
 if(bound)for(size_t y=0;y<hei(bound);y++)memset(f(bound)->bytes+y*str(bound),0x71,wid(bound)*2);
 return 0;
}
static void run_test(U w,U h){
 Fake a0={w,h,w+16,w+32,64,2,0,0x34323066,11,1,NULL};
 Fake b0={w/2,h,w+48,0,0,0,0,0x32433038,12,1,NULL};
 a0.alloc=a0.offset+a0.stride*a0.h+a0.uvstride*a0.h/2;b0.alloc=b0.stride*b0.h;
 a0.bytes=malloc(a0.alloc);b0.bytes=malloc(b0.alloc);assert(a0.bytes&&b0.bytes);
 memset(a0.bytes,0xcc,a0.alloc);memset(b0.bytes,0xdd,b0.alloc);
 Packed p={0};p.backing=&b0;p.backing_w=w/2;p.backing_h=h;p.owner=&renderer;
 p.active_source=&a0;p.active_program=15;int initial=bind_calls;
 assert(!substitute(&p,ctx,NULL,&a0,0xde1,0x8227,w/2,h,0x8227,0x1401,0,0)); /* inactive */
 p.active=1;
 assert(!substitute(&p,ctx,NULL,&a0,0xde1,0x1903,w/2,h,0x1903,0x1401,0,0));
 assert(!substitute(&p,ctx,NULL,&a0,0xde1,0x8227,w/2,h/2,0x8227,0x1401,0,0));
 assert(!substitute(&p,ctx,NULL,&a0,0xde1,0x8227,w/2,h,0x8227,0x1401,1,0));
 assert(bind_calls==initial&&a0.refs==1);
 /* Invalid plane stride/overlap refuses and leaves byte ranges untouched. */
 size_t old=a0.stride;a0.stride=w-2;
 assert(!copy_rows(&a0,&b0,w/2,h,1));a0.stride=old;
 assert(!memcmp(a0.bytes,"\xcc\xcc\xcc\xcc",4));
 assert(substitute(&p,ctx,NULL,&a0,0xde1,0x8227,w/2,h,0x8227,0x1401,0,0));
 assert(p.pending&&a0.refs==2&&p.texture==21&&bound==&b0&&bind_calls==initial+1);
 for(U y=0;y<h;y++){
  assert(!memcmp((unsigned char*)pb(&a0,0)+(size_t)y*a0.stride,b0.bytes+(size_t)y*b0.stride,w));
  for(size_t j=w;j<b0.stride;j++)assert(b0.bytes[y*b0.stride+j]==0xdd);
 }
 p.active=0;assert(!pthread_setspecific(fix_key,&p));
 assert(!traced_render(&renderer,NULL,15,0,0,(int)w/2,(int)h));
 assert(!p.pending&&a0.refs==1);
 for(U y=0;y<h;y++){
  unsigned char *row=(unsigned char*)pb(&a0,0)+(size_t)y*a0.stride;
  for(U j=0;j<w;j++)assert(row[j]==0x71);
  for(size_t j=w;j<a0.stride;j++)assert(row[j]==0xcc);
 }
 for(size_t j=0;j<a0.offset;j++)assert(a0.bytes[j]==0xcc);
 for(size_t j=0;j<a0.uvstride*h/2;j++)assert(((unsigned char*)pb(&a0,1))[j]==0xcc);
 /* Wrong attachment or viewport must not replace original bytes. */
 memset(a0.bytes,0xcc,a0.alloc);p.active=1;p.owner=&renderer;
 assert(substitute(&p,ctx,NULL,&a0,0xde1,0x8227,w/2,h,0x8227,0x1401,0,0));p.active=0;
 attachment=99;assert(traced_render(&renderer,NULL,15,0,0,(int)w/2,(int)h));attachment=21;
 for(size_t j=0;j<a0.alloc;j++)assert(a0.bytes[j]==0xcc);
 p.active=1;p.owner=&renderer;assert(substitute(&p,ctx,NULL,&a0,0xde1,0x8227,w/2,h,0x8227,0x1401,0,0));p.active=0;
 assert(traced_render(&renderer,NULL,15,0,0,(int)w/2,(int)h-1));
 for(size_t j=0;j<a0.alloc;j++)assert(a0.bytes[j]==0xcc);
 p.active=1;p.owner=&renderer;bind_ok=0;
 assert(!substitute(&p,ctx,NULL,&a0,0xde1,0x8227,w/2,h,0x8227,0x1401,0,0));bind_ok=1;
 assert(!p.pending&&a0.refs==1);
 assert(!pthread_setspecific(fix_key,NULL));bound=NULL;free(a0.bytes);free(b0.bytes);
}
int main(void){
 a.IOSurfaceGetWidth=wid;a.IOSurfaceGetHeight=hei;a.IOSurfaceGetBytesPerRow=str;
 a.IOSurfaceGetBytesPerElement=elem;a.IOSurfaceGetPlaneCount=npl;a.IOSurfaceGetAllocSize=alloc;
 a.IOSurfaceGetPixelFormat=fmt;a.IOSurfaceGetID=sid;a.IOSurfaceGetBaseAddress=base;
 a.IOSurfaceGetWidthOfPlane=pw;a.IOSurfaceGetHeightOfPlane=ph;a.IOSurfaceGetBytesPerRowOfPlane=ps;
 a.IOSurfaceGetBytesPerElementOfPlane=pe;a.IOSurfaceGetBaseAddressOfPlane=pb;
 x.IOSurfaceLock=lockok;x.IOSurfaceUnlock=lockok;x.CFRetain=retain;x.CFRelease=release;
 x.msg0=getctx;x.glFinish=finish;x.glGetIntegerv=getint;x.glCheckFramebufferStatus=status;
 x.glGetFramebufferAttachmentParameteriv=getattachment;original=bind_mock;original_render=render_mock;
 assert(!pthread_key_create(&fix_key,NULL));fix_key_ready=1;
 run_test(128,128);run_test(258,130);run_test(4032,3024);
 assert(finish_calls>0&&render_calls==9&&bind_calls==12);
 pthread_key_delete(fix_key);puts("HDR guarded fix tests: PASS");
}
