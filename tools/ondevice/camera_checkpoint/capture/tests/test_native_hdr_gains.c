/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
typedef struct Obj {int type,v;struct Obj *values[3],*attached;uint32_t mode;} Obj;
typedef Obj *CFTypeRef,*CFMutableDictionaryRef,*CFStringRef,*CFNumberRef,*CMSampleBufferRef;
enum {STRING=1,NUM,DICT,SAMPLE};
#define kCFNumberSInt32Type 3
#define kCMAttachmentMode_ShouldPropagate 1
static Obj keys[3]={{.type=STRING,.v=0},{.type=STRING,.v=1},{.type=STRING,.v=2}},att_key={.type=STRING};
static CFStringRef agc=&keys[0],sensor=&keys[1],isp=&keys[2],att=&att_key;
static CFStringRef *p_kFigCaptureStreamMetadata_AGC=&agc;
static CFStringRef *p_kFigCaptureStreamMetadata_sensorDGain=&sensor;
static CFStringRef *p_kFigCaptureStreamMetadata_ispDGain=&isp;
static CFStringRef *p_kFigCaptureSampleBufferAttachmentKey_MetadataDictionary=&att;
static bool fail_alloc;
static bool meta_exposure_symbols(void){return true;}
static unsigned type(Obj *o){return o->type;}
static unsigned string_type(void){return STRING;}
static unsigned p_CFDictionaryGetTypeID(void){return DICT;}
static bool equal(Obj *a,Obj *b){return a==b;}
static unsigned (*p_CFGetTypeID)(Obj*)=type;
static unsigned (*p_CFStringGetTypeID)(void)=string_type;
static bool (*p_CFEqual)(Obj*,Obj*)=equal;
static bool nb_role_number(Obj *n,int32_t value){return n&&n->type==NUM&&n->v==value;}
static Obj *p_CFNumberCreate(void *a,int t,const void *v){
    assert(!a&&t==3);
    if(fail_alloc)return NULL;
    Obj *o=calloc(1,sizeof(*o));assert(o);o->type=NUM;o->v=*(const int32_t*)v;return o;
}
static void p_CFRelease(Obj *o){free(o);}
static Obj *p_CFDictionaryGetValue(Obj *d,Obj *k){assert(d->type==DICT&&k->v>=0&&k->v<3);return d->values[k->v];}
static void p_CFDictionarySetValue(Obj *d,Obj *k,Obj *o){
    Obj **slot=&d->values[k->v];assert(!*slot);*slot=malloc(sizeof(*o));assert(*slot);**slot=*o;
}
static Obj *p_CMGetAttachment(Obj *sample,Obj *k,uint32_t *mode){
    assert(k==att);*mode=sample->mode;return sample->attached;
}
#include "../src/native_hdr_gain_values.h"
#include "../src/native_hdr_gains.h"
int main(void){
    HdrGains g=hdr_gains_from_ae(2048,983,256);
    assert(g.agc==2048&&g.sensor==256&&g.isp==983);
    assert(nb_gain_symbols()&&hdr_gains_valid(g));
    Obj d={.type=DICT},s={.type=SAMPLE,.mode=1,.attached=&d};
    assert(!nb_gain_write(&d,(HdrGains){1,0,1}));
    assert(!nb_gain_write(&d,(HdrGains){1,1,0xa5a5}));
    fail_alloc=true;assert(!nb_gain_write(&d,g));fail_alloc=false;
    assert(nb_gain_write(&d,g));
    assert(d.values[0]->v==2048&&d.values[1]->v==256&&d.values[2]->v==983);
    assert(nb_gain_verify(&s,g)&&!nb_gain_write(&d,g));
    s.mode=0;assert(!nb_gain_verify(&s,g));s.mode=1;
    d.values[1]->type=STRING;assert(!nb_gain_verify(&s,g));d.values[1]->type=NUM;
    d.values[2]->v=256;assert(!nb_gain_verify(&s,g));
    isp=sensor;assert(!nb_gain_symbols());isp=&keys[2];
    agc=NULL;assert(!nb_gain_symbols());
    for(unsigned i=0;i<3;i++)free(d.values[i]);
    puts("Native HDR gains exact mapping, typed attachment, duplicate/missing/invalid rejection PASS");
}
