/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
typedef struct Obj {int type,v;struct Obj *pre,*seq,*attached;uint32_t mode;} Obj;
typedef Obj *CFTypeRef,*CFMutableDictionaryRef,*CFStringRef,*CFNumberRef,*CMSampleBufferRef;
enum {STRING=1,NUM,DICT,SAMPLE};
#define kCFNumberSInt32Type 3
#define kCMAttachmentMode_ShouldPropagate 1
static Obj pre_key={.type=STRING},seq_key={.type=STRING},att_key={.type=STRING};
static CFStringRef pre=&pre_key,seq=&seq_key,att=&att_key;
static CFStringRef *p_kFigCaptureStreamMetadata_PreBracketingFrame=&pre;
static CFStringRef *p_kFigCaptureStreamMetadata_BracketedCaptureSequenceNumber=&seq;
static CFStringRef *p_kFigCaptureSampleBufferAttachmentKey_MetadataDictionary=&att;
static bool symbols=true,fail_alloc;
static bool meta_exposure_symbols(void){return symbols;}
static unsigned p_CFGetTypeID(Obj *o){return (unsigned)o->type;}
static unsigned p_CFStringGetTypeID(void){return STRING;}
static unsigned p_CFNumberGetTypeID(void){return NUM;}
static unsigned p_CFDictionaryGetTypeID(void){return DICT;}
static bool p_CFEqual(Obj *a,Obj *b){return a==b;}
static bool p_CFNumberGetValue(Obj *n,int t,void *v){assert(t==3);*(int32_t*)v=n->v;return true;}
static Obj *p_CFNumberCreate(void *a,int t,const void *v){
    assert(!a&&t==3);
    if(fail_alloc)return NULL;
    Obj *o=calloc(1,sizeof(*o));assert(o);o->type=NUM;o->v=*(const int32_t*)v;return o;
}
static void p_CFRelease(Obj *o){free(o);}
static Obj *p_CFDictionaryGetValue(Obj *d,Obj *k){assert(d->type==DICT);return k==pre?d->pre:d->seq;}
static void p_CFDictionarySetValue(Obj *d,Obj *k,Obj *o){
    Obj **slot=k==pre?&d->pre:&d->seq;assert(!*slot);*slot=malloc(sizeof(*o));assert(*slot);**slot=*o;
}
static Obj *p_CMGetAttachment(Obj *sample,Obj *k,uint32_t *mode){
    assert(k==att);*mode=sample->mode;return sample->attached;
}
#include "../src/native_hdr_roles.h"
int main(void){
    assert(nb_role_symbols());
    for(unsigned step=0;step<4;++step){
        Obj d={.type=DICT},s={.type=SAMPLE,.mode=1,.attached=&d};
        assert(nb_role_write(&d,step));
        assert(d.pre&&d.pre->v==(step==0?1:0));
        assert(step==0?!d.seq:d.seq&&d.seq->v==(int)step);
        assert(nb_role_verify(&s,step));
        assert(!nb_role_verify(&s,(step+1)%4));
        assert(!nb_role_write(&d,step));
        s.mode=0;assert(!nb_role_verify(&s,step));
        s.mode=1;d.pre->type=STRING;assert(!nb_role_verify(&s,step));
        free(d.pre);free(d.seq);
    }
    Obj d={.type=DICT};
    assert(!nb_role_write(&d,4));
    pre=NULL;assert(!nb_role_symbols()&&!nb_role_write(&d,0));pre=&pre_key;
    seq=pre;assert(!nb_role_symbols());seq=&seq_key;
    fail_alloc=true;assert(!nb_role_write(&d,0)&&!d.pre);
    puts("HDR role metadata: typed reference + 1-based bracket sequence, attachment verification and failure gates PASS");
}
