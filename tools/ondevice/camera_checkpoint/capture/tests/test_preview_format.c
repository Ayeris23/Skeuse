/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <assert.h>
#include "../src/h6isp_mediacapture.c"
static CFTypeRef attachment[3];
static uint32_t modes[3];
static unsigned retained,released,sets,removes,calls,owners=1;
static size_t width=4032;
static uint32_t pix=PIXFMT_420F;
static OSStatus forced_error=0;
static CFArrayRef keys(void){return (void*)20;}
static CFIndex count(CFArrayRef a){assert(a==(void*)20);return 3;}
static const void *getkey(CFArrayRef a,CFIndex i){assert(a==(void*)20&&i>=0&&i<3);return (void*)(uintptr_t)(30+i);}
static CFTypeRef retain(CFTypeRef x){assert(x);++retained;return x;}
static void release(CFTypeRef x){assert(x);++released;}
static CFIndex refcount(CFTypeRef x){assert(x==(void*)7);return owners;}
static bool equal(CFTypeRef a,CFTypeRef b){return a==b;}
static unsigned key_index(CFStringRef k){unsigned i=(unsigned)((uintptr_t)k-30);assert(i<3);return i;}
static CFTypeRef get(CVBufferRef p,CFStringRef k,uint32_t *m){assert(p==(void*)7);unsigned i=key_index(k);*m=modes[i];return attachment[i];}
static void set(CVBufferRef p,CFStringRef k,CFTypeRef v,uint32_t m){assert(p==(void*)7);unsigned i=key_index(k);attachment[i]=v;modes[i]=m;++sets;}
static void remove_key(CVBufferRef p,CFStringRef k){assert(p==(void*)7);attachment[key_index(k)]=NULL;++removes;}
static size_t getw(CVPixelBufferRef p){assert(p==(void*)7);return width;}
static size_t geth(CVPixelBufferRef p){assert(p==(void*)7);return 3024;}
static uint32_t getpix(CVPixelBufferRef p){assert(p==(void*)7);return pix;}
static bool matches(CMVideoFormatDescriptionRef f,CVPixelBufferRef p){
    assert(f==(void*)6 && p==(void*)7);
    return width==4032 && pix==PIXFMT_420F && attachment[0]==(void*)40 && !attachment[1] && attachment[2]==(void*)42;
}
static OSStatus create(CFAllocatorRef a,CVPixelBufferRef p,bool ready,void *cb,void *ref,
                     CMVideoFormatDescriptionRef f,const CMSampleTimingInfo *t,CMSampleBufferRef *out) {
    assert(!a&&ready&&!cb&&!ref&&t);++calls;*out=NULL;
    if(forced_error)return forced_error;
    if(!matches(f,p))return PREVIEW_INVALID_MEDIA_FORMAT;
    *out=(void*)9;return 0;
}
int main(void) {
    H6Stream st={0};H6Session s={0};CMSampleTimingInfo timing={0};
    CMSampleBufferRef sample=NULL;
    st.active_fmt_desc=(void*)6;st.slots[3].bgra_pb=(void*)7;s.ring_active=true;s.id=1;
    p_CFRetain=retain;p_CFRelease=release;p_CFEqual=equal;p_CFGetRetainCount=refcount;
    p_CFArrayGetCount=count;p_CFArrayGetValueAtIndex=getkey;
    p_CMVideoFormatDescriptionGetExtensionKeysCommonWithImageBuffers=keys;
    p_CMVideoFormatDescriptionMatchesImageBuffer=matches;
    p_CVBufferGetAttachment=get;p_CVBufferSetAttachment=set;p_CVBufferRemoveAttachment=remove_key;
    p_CVPixelBufferGetWidth=getw;p_CVPixelBufferGetHeight=geth;p_CVPixelBufferGetPixelFormatType=getpix;
    p_CMSampleBufferCreateForImageBuffer=create;
    attachment[0]=(void*)40;attachment[2]=(void*)42;modes[0]=1;modes[2]=1;
    preview_format_capture(&st,(void*)7);
    assert(st.preview_format.ready && retained==5);
#define SAMPLE() preview_create_sample(&st,&s,&st.slots[3],(void*)7,&timing,&sample)
    assert(SAMPLE()==0 && sample==(void*)9 && calls==1 && sets==0);
    attachment[0]=(void*)41;attachment[1]=(void*)43;attachment[2]=NULL;
    assert(SAMPLE()==0 && sample==(void*)9 && calls==3 && sets==2 && removes==1);
    assert(st.preview_format.repaired==1 && st.preview_format.seen_slots==8 && modes[2]==1);
    /* Another consumer owns it: do not mutate an already-published buffer. */
    attachment[0]=(void*)41;owners=2;
    assert(SAMPLE()==PREVIEW_INVALID_MEDIA_FORMAT && !sample && sets==2 && calls==4);
    owners=1;width=3264;
    assert(SAMPLE()==PREVIEW_INVALID_MEDIA_FORMAT && sets==2 && calls==5);
    width=4032;pix=0x42475241;
    assert(SAMPLE()==PREVIEW_INVALID_MEDIA_FORMAT && sets==2 && calls==6);
    pix=PIXFMT_420F;forced_error=-12730;
    assert(SAMPLE()==-12730 && sets==2 && calls==7);
    forced_error=0;s.ring_active=false;
    assert(SAMPLE()==PREVIEW_INVALID_MEDIA_FORMAT && sets==2 && calls==8);
    s.ring_active=true;
    assert(SAMPLE()==0 && sets==3 && calls==10);
    preview_format_clear(&st);
    assert(released==retained && !st.preview_format.ready);
    p_CMVideoFormatDescriptionGetExtensionKeysCommonWithImageBuffers=NULL;
    preview_format_capture(&st,(void*)7);
    attachment[0]=(void*)41;
    assert(!st.preview_format.ready && SAMPLE()==PREVIEW_INVALID_MEDIA_FORMAT && sets==3);
    return 0;
}
