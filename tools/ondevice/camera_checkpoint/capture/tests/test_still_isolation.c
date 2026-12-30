/* GPL-2.0-or-later. Execute the real dedicated-still helper with fake
 * reference-counted CF/CV/CM objects. No Apple framework on this host. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
typedef int OSStatus;
typedef long CFIndex;
typedef const void *CFTypeRef;
typedef const void *CFStringRef;
typedef struct Obj {
    int kind,refs,attachments;
    unsigned sid,w,h,pf;
    struct Obj *image,*desc;
} Obj;
typedef Obj *CVPixelBufferRef,*IOSurfaceRef,*CMVideoFormatDescriptionRef,*CMSampleBufferRef,*CFMutableDictionaryRef;
typedef struct {struct {long long value;int timescale;} presentationTimeStamp;} CMSampleTimingInfo;
typedef struct {unsigned serial,step,targets[4],measured;} NativeBracket;
typedef struct {bool ring_active,ring_hdr,ring_fault;uint32_t ring_last_fw;unsigned id;} H6Session;
typedef struct {NativeBracket native_bracket;unsigned channel,frame_count,still_count,nh_last_still_frame;Obj *active_fmt_desc,*still_queue;} H6Stream;
typedef struct {Obj *surf;unsigned sid;} H6BufferSlot;
#define HDR_W 4032u
#define HDR_H 3024u
#define PIXFMT_420F 0x34323066u
#define kFigBaseObjectError_AllocationFailed (-12786)
#define kFigBaseObjectError_InvalidParameter (-12780)
#define kCVAttachmentMode_ShouldPropagate 1u
#define kCMAttachmentMode_ShouldPropagate 1u
enum {DICT=1,PIX,DESC,SAMPLE,FAIL_ATTRS,FAIL_ALLOC,FAIL_SURF,FAIL_GEOM,FAIL_COPY,FAIL_DESC,FAIL_SAMPLE,FAIL_QUEUE};
static unsigned live,dictcalls,serial,fail,copies,attachcalls,matchcalls,publishes,release_calls;
static Obj *queued;
static bool reject_measured, reject_role_write, reject_role_verify;
static unsigned role_writes,role_verifies;
static unsigned verified;
static Obj source={.kind=PIX,.refs=1,.sid=1}, cached={.kind=DESC,.refs=1};
static const CFStringRef key="test";
#define KEY(n) static const CFStringRef *p_##n=&key
KEY(kCVPixelBufferWidthKey); KEY(kCVPixelBufferHeightKey); KEY(kCVPixelBufferPixelFormatTypeKey);
KEY(kCVPixelBufferBytesPerRowAlignmentKey); KEY(kCVPixelBufferIOSurfacePropertiesKey);
KEY(kCVImageBufferYCbCrMatrixKey); KEY(kCVImageBufferYCbCrMatrix_ITU_R_709_2);
KEY(kCVImageBufferColorPrimariesKey); KEY(kCVImageBufferColorPrimaries_ITU_R_709_2);
KEY(kCVImageBufferTransferFunctionKey); KEY(kCVImageBufferTransferFunction_ITU_R_709_2);
KEY(kFigCaptureSampleBufferAttachmentKey_MetadataDictionary);
static Obj *newobj(int kind){Obj *o=calloc(1,sizeof(*o));assert(o);o->kind=kind;o->refs=1;live++;return o;}
static void p_CFRelease(Obj *o) {
    assert(o && o!=&source && o!=&cached && o->refs>0);release_calls++;
    if(--o->refs)return;
    if(o->image)p_CFRelease(o->image);
    if(o->desc)p_CFRelease(o->desc);
    free(o);live--;
}
static CFMutableDictionaryRef dict_create(void){if(++dictcalls==2&&fail==FAIL_ATTRS)return NULL;return newobj(DICT);}
static void dict_set_i32(Obj *o,CFStringRef k,int32_t v){assert(o&&k&&v);}
static void p_CFDictionarySetValue(Obj *d,CFStringRef k,Obj *v){assert(d&&k&&v);}
static OSStatus p_CVPixelBufferCreate(void *a,size_t w,size_t h,uint32_t pf,Obj *attrs,Obj **out){
    assert(!a&&attrs&&w==HDR_W&&h==HDR_H&&pf==PIXFMT_420F);
    if(fail==FAIL_ALLOC)return -1;
    Obj *o=newobj(PIX);o->sid=++serial+10;o->w=(unsigned)w;o->h=(unsigned)h;o->pf=pf;
    if(fail==FAIL_GEOM)o->w--;
    *out=o;return 0;
}
static IOSurfaceRef p_CVPixelBufferGetIOSurface(Obj *o){return fail==FAIL_SURF?&source:o;}
static uint32_t p_IOSurfaceGetID(Obj *o){return o->sid;}
static size_t mock_width(Obj *o){return o->w;} static size_t mock_height(Obj *o){return o->h;}
static uint32_t mock_format(Obj *o){return o->pf;}
static size_t (*p_CVPixelBufferGetWidth)(Obj *)=mock_width;
static size_t (*p_CVPixelBufferGetHeight)(Obj *)=mock_height;
static uint32_t (*p_CVPixelBufferGetPixelFormatType)(Obj *)=mock_format;
static void p_CVBufferSetAttachment(Obj *o,CFStringRef k,CFTypeRef v,uint32_t mode){
    assert(o->kind==PIX&&k&&v&&mode==1);o->attachments++;
}
static bool rear_needs_rotate180(void){return true;}
static bool trial_copy_nv12(Obj *s,Obj *d,uint32_t w,uint32_t h,bool rotate){
    assert(s==&source&&d!=s&&d->attachments==3&&w==HDR_W&&h==HDR_H&&rotate);copies++;
    return fail!=FAIL_COPY;
}
static OSStatus p_CMVideoFormatDescriptionCreateForImageBuffer(void *a,Obj *p,Obj **out) {
    assert(!a&&p->kind==PIX&&p->attachments==3);
    if(fail==FAIL_DESC)return -2;
    *out=newobj(DESC);(*out)->sid=p->sid;return 0;
}
static bool matches(Obj *d,Obj *p){matchcalls++;return d->sid==p->sid;}
static bool (*p_CMVideoFormatDescriptionMatchesImageBuffer)(Obj *,Obj *)=matches;
static OSStatus p_CMSampleBufferCreateForImageBuffer(void *a,Obj *p,bool ready,void *cb,void *ctx,Obj *d,const CMSampleTimingInfo *t,Obj **out) {
    assert(!a&&ready&&!cb&&!ctx&&t&&p!=&source&&d!=&cached&&p->sid==d->sid);
    if(fail==FAIL_SAMPLE)return -12743;
    *out=newobj(SAMPLE);(*out)->image=p;p->refs++;(*out)->desc=d;d->refs++;return 0;
}
static void p_CMSetAttachment(Obj *s,CFStringRef k,Obj *m,uint32_t mode){
    assert(s->kind==SAMPLE&&k&&m&&mode==1);attachcalls++;
}
static bool meta_attach_exposure_kind(H6Session *s,Obj *sample,Obj *dict,uint32_t frame,uint32_t us,bool probe,double iso){
    assert(s&&s->ring_active&&s->ring_hdr&&!probe&&frame==123&&us==25000&&iso==200.5);
    if(reject_measured)return false;
    ++verified;p_CMSetAttachment(sample,key,dict,1);return true;
}
static bool nb_role_write(Obj *dict,unsigned step){
    assert(dict&&step<=3);++role_writes;return !reject_role_write;
}
static bool nb_role_verify(Obj *sample,unsigned step){
    assert(sample&&step<=3);++role_verifies;return !reject_role_verify;
}
static CFIndex p_CMBufferQueueGetBufferCount(Obj *q){(void)q;return queued?1:0;}
static OSStatus p_CMBufferQueueEnqueue(Obj *q,Obj *s){
    (void)q;assert(!queued&&s->kind==SAMPLE);
    if(fail==FAIL_QUEUE)return -3;
    queued=s;s->refs++;publishes++;return 0;
}
static uint64_t trial_now_ns(void){return 123;}
static int nb_ev(unsigned step){return step==1?2:step==3?-2:0;}
static void nh_log(const char *fmt,...){(void)fmt;}
static void h6log(const char *fmt,...){(void)fmt;}
static void nh_dump_tree(Obj *m,const char *kind,const char *p,unsigned depth,unsigned *budget,int hex){(void)m;(void)kind;(void)p;(void)depth;(void)budget;(void)hex;}
#define NH_ARM "/mock/trace"
static int access(const char *path,int mode){(void)path;(void)mode;return 0;}
#include "../src/native_hdr_gain_values.h"
static bool reject_gain_write,reject_gain_verify;
static bool nb_gain_write(Obj *dict,HdrGains g) {assert(dict&&g.agc==512&&g.sensor==256&&g.isp==291);return !reject_gain_write;}
static bool nb_gain_verify(Obj *sample,HdrGains g) {assert(sample&&g.agc==512&&g.sensor==256&&g.isp==291);return !reject_gain_verify;}
#include "../src/native_still_isolate.h"
int main(void) {
    H6Stream st={.native_bracket={.serial=1,.step=1,.targets={64,256,64,32}},.active_fmt_desc=&cached,.frame_count=99,.still_count=2};
    H6BufferSlot slot={&source,1};CMSampleTimingInfo t={{1,1000}};Obj metadata={.kind=DICT,.refs=1};
    assert(nb_deliver_isolated(&st,&slot,&t,&metadata,NULL,0,0,0.0,(HdrGains){0})==0);
    assert(queued&&queued->image!=&source&&queued->desc!=&cached&&queued->image->refs==1&&queued->desc->refs==1);
    assert(queued->image->sid==queued->desc->sid&&matchcalls==2&&copies==1&&attachcalls==1&&publishes==1);
    assert(live==3&&st.nh_last_still_frame==99);p_CFRelease(queued);queued=NULL;assert(!live);
    for(fail=FAIL_ATTRS;fail<=FAIL_QUEUE;fail++){
        dictcalls=0;
        assert(nb_deliver_isolated(&st,&slot,&t,&metadata,NULL,0,0,0.0,(HdrGains){0})!=0);
        assert(!queued&&!live&&publishes==1);
    }
    fail=0;dictcalls=0;p_CMVideoFormatDescriptionMatchesImageBuffer=NULL;
    assert(nb_deliver_isolated(&st,&slot,&t,NULL,NULL,0,0,0.0,(HdrGains){0})==0&&queued&&publishes==2);
    p_CFRelease(queued);queued=NULL;assert(!live);
    st.native_bracket.measured=1;
    H6Session ses={.ring_active=true,.ring_hdr=true,.ring_last_fw=123,.id=1};
    assert(nb_deliver_isolated(&st,&slot,&t,&metadata,&ses,123,25000,200.5,(HdrGains){512,256,291})==0);
    assert(verified==1&&publishes==3&&queued&&role_writes==1&&role_verifies==1);p_CFRelease(queued);queued=NULL;assert(!live);
    reject_measured=true;
    assert(nb_deliver_isolated(&st,&slot,&t,&metadata,&ses,123,25000,200.5,(HdrGains){512,256,291})!=0);
    assert(!live&&!queued&&publishes==3&&verified==1);
    reject_measured=false;
    assert(nb_deliver_isolated(&st,&slot,&t,&metadata,&ses,122,25000,200.5,(HdrGains){512,256,291})!=0);
    assert(nb_deliver_isolated(&st,&slot,&t,NULL,&ses,123,25000,200.5,(HdrGains){512,256,291})!=0);
    assert(nb_deliver_isolated(&st,&slot,&t,&metadata,&ses,123,0,200.5,(HdrGains){512,256,291})!=0);
    ses.ring_fault=true;
    assert(nb_deliver_isolated(&st,&slot,&t,&metadata,&ses,123,25000,200.5,(HdrGains){512,256,291})!=0);
    assert(!live&&!queued&&publishes==3&&verified==1);
    ses.ring_fault=false;
    reject_role_write=true;
    assert(nb_deliver_isolated(&st,&slot,&t,&metadata,&ses,123,25000,200.5,(HdrGains){512,256,291})!=0);
    assert(!live&&!queued&&publishes==3&&verified==1);
    reject_role_write=false;reject_role_verify=true;
    assert(nb_deliver_isolated(&st,&slot,&t,&metadata,&ses,123,25000,200.5,(HdrGains){512,256,291})!=0);
    assert(!live&&!queued&&publishes==3&&verified==2);
    reject_role_verify=false;reject_gain_write=true;
    assert(nb_deliver_isolated(&st,&slot,&t,&metadata,&ses,123,25000,200.5,(HdrGains){512,256,291})!=0);
    assert(!live&&!queued&&publishes==3);
    reject_gain_write=false;reject_gain_verify=true;
    assert(nb_deliver_isolated(&st,&slot,&t,&metadata,&ses,123,25000,200.5,(HdrGains){512,256,291})!=0);
    assert(!live&&!queued&&publishes==3);
    reject_gain_verify=false;
    assert(nb_deliver_isolated(&st,&slot,&t,&metadata,&ses,123,25000,200.5,(HdrGains){512,0,291})!=0);
    assert(!live&&!queued&&publishes==3);
    puts("Native still isolation: independent image/description, metadata, queue ownership, optional matcher and all failure cleanup PASS");
}
