/* Exercise real native_bracket_impl.h with simulated CF property payload,
 * monotonic time, ISP target writes, surfaces and still queue. */
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <assert.h>
#include "../src/native_bracket_state.h"
typedef const void *CFTypeRef;
typedef const void *CFStringRef;
typedef const void *CFDictionaryRef;
typedef const void *CFArrayRef;
typedef long CFIndex;
typedef unsigned long CFTypeID;
typedef int OSStatus;
enum {kCFStringEncodingUTF8=1,kCFNumberFloat64Type=6,kFigBaseObjectError_InvalidParameter=-12780};
enum {T_BOOL=1,T_NUM,T_ARRAY,T_DICT};
#define HDR_W 4032u
#define HDR_H 3024u
#define PIXFMT_420F 0x34323066u
#define HDR_ARM_FLAG "/mock/custom-arm"
#define HDR_REQ "/mock/custom-request"
#define META_HDR_ARM "/mock/measured-hdr"
typedef struct Node {unsigned type; double n; const struct Node *v[3];} Node;
static const Node yes={T_BOOL,1,{0}},two={T_NUM,2,{0}},zero={T_NUM,0,{0}},neg={T_NUM,-2,{0}};
static const Node arr={T_ARRAY,0,{&two,&zero,&neg}},dict={T_DICT,0,{&arr,&yes,0}};
static CFTypeID p_CFGetTypeID(CFTypeRef v){return ((const Node*)v)->type;}
static CFTypeID p_CFDictionaryGetTypeID(void){return T_DICT;}
static CFTypeID p_CFBooleanGetTypeID(void){return T_BOOL;}
static CFTypeID p_CFNumberGetTypeID(void){return T_NUM;}
static CFTypeID array_id(void){return T_ARRAY;}
static CFTypeID (*p_CFArrayGetTypeID)(void)=array_id;
static bool p_CFBooleanGetValue(CFTypeRef v){return ((const Node*)v)->n!=0;}
static CFStringRef p_CFStringCreateWithCString(void *a,const char *k,unsigned enc){(void)a;(void)enc;return k;}
static void p_CFRelease(CFTypeRef v){(void)v;}
static CFTypeRef p_CFDictionaryGetValue(CFDictionaryRef d,CFStringRef key) {
    const Node *n=d;
    return !strcmp(key,"AEBracketedCaptureParams")?n->v[0]:
           !strcmp(key,"ProvidePreBracketedFrame")?n->v[1]:NULL;
}
static CFIndex array_count(CFArrayRef a){(void)a;return 3;}
static CFTypeRef array_at(CFArrayRef a,CFIndex i){return ((const Node*)a)->v[i];}
static CFIndex (*p_CFArrayGetCount)(CFArrayRef)=array_count;
static CFTypeRef (*p_CFArrayGetValueAtIndex)(CFArrayRef,CFIndex)=array_at;
static bool p_CFNumberGetValue(CFTypeRef v,int t,void *out){(void)t;*(double*)out=((const Node*)v)->n;return true;}
typedef struct {
    NativeBracket native_bracket;
    int running,channel,trial_full_photo,trial_yuv_photo,ae_enabled,ae_locked,still_pending,hdr_failed;
    unsigned out_w,out_h,out_pixfmt,rear_target,hdr_fixed_target,frame_count;
    struct {int mode;} hdr_camera;
    void *still_queue;
} H6Stream;
typedef struct {void *surf;} H6BufferSlot;
static uint64_t sim_ns;
static unsigned writes[16],nwrite,queue_count;
static int armed=1;
static int access(const char *path,int mode){(void)mode;return ((!strcmp(path,NB_ARM)||!strcmp(path,META_HDR_ARM))&&armed)?0:-1;}
static unsigned hdr_read_target(void){return 0;}
static long p_CMBufferQueueGetBufferCount(void *q){(void)q;return (long)queue_count;}
static int p_IOSurfaceLock(void *s,int mode,void *seed){(void)s;(void)mode;(void)seed;return 0;}
static int p_IOSurfaceUnlock(void *s,int mode,void *seed){(void)s;(void)mode;(void)seed;return 0;}
static void *p_IOSurfaceGetBaseAddressOfPlane(void *s,int p){(void)p;return s;}
static size_t p_IOSurfaceGetBytesPerRowOfPlane(void *s,int p){(void)s;(void)p;return HDR_W;}
static uint64_t trial_now_ns(void){return sim_ns;}
static unsigned hc_ms(uint64_t t,uint64_t s){return t>=s?(unsigned)((t-s)/1000000u):0;}
static int hc_send(H6Stream *s,unsigned target,const char *name){
    (void)name;assert(nwrite<16);writes[nwrite++]=target;s->rear_target=target;return 0;
}
static void nh_log(const char *fmt,...){(void)fmt;}
static void h6log(const char *fmt,...){(void)fmt;}
#include "../src/native_bracket_impl.h"
static void init(H6Stream *st) {
    memset(st,0,sizeof(*st));st->running=1;st->trial_full_photo=1;st->trial_yuv_photo=1;
    st->ae_enabled=1;st->out_w=HDR_W;st->out_h=HDR_H;st->out_pixfmt=PIXFMT_420F;
    st->rear_target=64;st->still_queue=st;nwrite=0;queue_count=0;armed=1;sim_ns=1000000000;
}
static void advance(H6Stream *st,H6BufferSlot *slot,unsigned luma) {
    memset(slot->surf,(int)luma,HDR_W*HDR_H);
    for(unsigned i=0;i<40;i++){
        sim_ns+=40000000;st->frame_count++;
        if(nb_frame(st,slot,sim_ns,1)){
            nb_published(st,0);return;
        }
    }
    assert(!"expected publication");
}
int main(void){
    H6Stream st;H6BufferSlot slot={malloc(HDR_W*HDR_H)};assert(slot.surf);OSStatus rc=1;
    init(&st);
    assert(nb_parse_request(&dict)==1&&nb_parse_request(NULL)==0);
    Node wrong=dict;wrong.v[1]=&zero;assert(nb_parse_request(&wrong)==-1);
    assert(nb_request(&st,&dict,&rc)==1&&rc==0);
    assert(st.native_bracket.active&&nwrite==0);
    assert(nb_request(&st,&dict,&rc)==1&&rc!=0);
    advance(&st,&slot,60);assert(st.native_bracket.step==1&&writes[0]==256);
    advance(&st,&slot,100);assert(st.native_bracket.step==2&&writes[1]==64);
    advance(&st,&slot,60);assert(st.native_bracket.step==3&&writes[2]==32);
    advance(&st,&slot,35);assert(!st.native_bracket.active&&st.native_bracket.step==4&&nwrite==4&&writes[3]==64);
    init(&st);assert(nb_request(&st,&dict,&rc)&&!rc);
    queue_count=4;sim_ns+=40000000;assert(!nb_frame(&st,&slot,sim_ns,1)&&st.native_bracket.step==0);
    queue_count=0;advance(&st,&slot,60);
    armed=0;sim_ns+=40000000;assert(!nb_frame(&st,&slot,sim_ns,1)&&!st.native_bracket.active&&st.rear_target==64);
    init(&st);assert(nb_request(&st,&dict,&rc)&&!rc);advance(&st,&slot,60);
    sim_ns+=1900000000ULL;assert(!nb_frame(&st,&slot,sim_ns,1)&&!st.native_bracket.active&&st.rear_target==64);
    /* A calibrated still failure never advances the HDR step or changes
     * the sensor target; the very next fresh valid frame can retry. */
    init(&st);assert(nb_request(&st,&dict,&rc)&&!rc);
    st.native_bracket.measured=1;
    memset(slot.surf,60,HDR_W*HDR_H);sim_ns+=40000000;
    assert(nb_frame(&st,&slot,sim_ns,1));
    nb_published(&st,-12743);
    assert(st.native_bracket.active && !st.native_bracket.step && !nwrite && st.native_bracket.publish_failures==1);
    sim_ns+=40000000;assert(!nb_frame(&st,&slot,sim_ns,0));
    advance(&st,&slot,60);assert(st.native_bracket.step==1&&writes[0]==256);
    advance(&st,&slot,100);advance(&st,&slot,60);advance(&st,&slot,35);
    assert(!st.native_bracket.active&&st.native_bracket.step==4&&writes[3]==64);
    init(&st);assert(nb_request(&st,&dict,&rc)&&!rc);st.native_bracket.measured=1;
    nb_published(&st,-1);sim_ns+=1900000000ULL;
    assert(!nb_frame(&st,&slot,sim_ns,0)&&!st.native_bracket.active);
    free(slot.surf);puts("Native bracket simulated four-frame, duplicate, queue-full, cancellation and timeout tests PASS");
}
