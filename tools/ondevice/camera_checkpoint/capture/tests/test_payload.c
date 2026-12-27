/* Synthetic CoreFoundation types; validates the trace formatting and bounded
 * recursion on the host. Not a representation of Apple's actual request. */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdarg.h>
#include <stddef.h>
#include <string.h>
#include <stdbool.h>
#include <assert.h>
#include <unistd.h>
#include <fcntl.h>
typedef const void *CFTypeRef;
typedef const void *CFStringRef;
typedef const void *CFArrayRef;
typedef const void *CFDictionaryRef;
typedef long CFIndex;
typedef unsigned long CFTypeID;
typedef int32_t OSStatus;
enum { B=1,N,S,D,A,DATA };
enum { kCFNumberFloat64Type=6 };
typedef struct Obj {
    CFTypeID type; double num; const char *s;
    CFIndex n; const void *const *keys; const void *const *vals;
    const uint8_t *bytes;
} Obj;
static CFTypeID p_CFGetTypeID(CFTypeRef v){return ((const Obj *)v)->type;}
static CFTypeID bool_id(void){return B;}
static CFTypeID num_id(void){return N;}
static CFTypeID str_id(void){return S;}
static CFTypeID dict_id(void){return D;}
static CFTypeID array_id(void){return A;}
static CFTypeID data_id(void){return DATA;}
static CFTypeID (*p_CFBooleanGetTypeID)(void)=bool_id;
static CFTypeID (*p_CFNumberGetTypeID)(void)=num_id;
static CFTypeID (*p_CFStringGetTypeID)(void)=str_id;
static CFTypeID (*p_CFDictionaryGetTypeID)(void)=dict_id;
static CFTypeID (*p_CFArrayGetTypeID)(void)=array_id;
static CFTypeID (*p_CFDataGetTypeID)(void)=data_id;
static bool p_CFBooleanGetValue(CFTypeRef v){return ((const Obj *)v)->num!=0;}
static bool p_CFNumberGetValue(CFTypeRef v,int t,void *out){(void)t;*(double *)out=((const Obj *)v)->num;return true;}
static void cfstr_to_cstr(CFStringRef v,char *out,size_t len){snprintf(out,len,"%s",v?((const Obj *)v)->s:"");}
static CFIndex count(CFTypeRef v){return ((const Obj *)v)->n;}
static CFIndex (*p_CFDictionaryGetCount)(CFDictionaryRef)=count;
static CFIndex (*p_CFArrayGetCount)(CFArrayRef)=count;
static CFIndex (*p_CFDataGetLength)(CFTypeRef)=count;
static const uint8_t *byteptr(CFTypeRef v){return ((const Obj *)v)->bytes;}
static const uint8_t *(*p_CFDataGetBytePtr)(CFTypeRef)=byteptr;
static const void *at(CFArrayRef v,CFIndex i){return ((const Obj *)v)->vals[i];}
static const void *(*p_CFArrayGetValueAtIndex)(CFArrayRef,CFIndex)=at;
static void getkv(CFDictionaryRef v,const void **k,const void **val){
    const Obj *o=v;for(CFIndex i=0;i<o->n;i++){k[i]=o->keys[i];val[i]=o->vals[i];}
}
static void (*p_CFDictionaryGetKeysAndValues)(CFDictionaryRef,const void **,const void **)=getkv;
static uint32_t (*nh_image_count)(void)=NULL;
static const char *(*nh_image_name)(uint32_t)=NULL;
static uint64_t mach_absolute_time(void){return 123;}
static char logpath[]="/tmp/nativehdr-test-log-XXXXXX";
static char armpath[]="/tmp/nativehdr-test-arm-XXXXXX";
#define NH_LOG logpath
#define NH_ARM armpath
#include "../src/native_hdr_trace.h"
int main(void){
    int fd=mkstemp(logpath);assert(fd>=0);close(fd);
    fd=mkstemp(armpath);assert(fd>=0);close(fd);
    const Obj ev={.type=S,.s="SyntheticEV"},low={.type=N,.num=-1.5},
        high={.type=N,.num=1.5},pre={.type=S,.s="ProvidePreBracketedFrame"},
        yes={.type=B,.num=1},br={.type=S,.s="AEBracketedCaptureParams"};
    const void *keys[]={&ev},*lowv[]={&low},*highv[]={&high};
    const Obj lo={.type=D,.n=1,.keys=keys,.vals=lowv},hi={.type=D,.n=1,.keys=keys,.vals=highv};
    const void *entries[]={&lo,&hi};
    const Obj array={.type=A,.n=2,.vals=entries};
    const void *rootk[]={&br,&pre},*rootv[]={&array,&yes};
    const Obj root={.type=D,.n=2,.keys=rootk,.vals=rootv};
    unsigned budget=128;
    nh_dump_tree(&root,"capture-request","StillImageCaptureNow",0,&budget,1);
    assert(budget==121);
    uint8_t bytes[70];memset(bytes,0xab,sizeof(bytes));
    const Obj data={.type=DATA,.n=70,.bytes=bytes};
    nh_dump_tree(&data,"capture-request","TestData",0,&budget,1);
    FILE *f=fopen(logpath,"r");assert(f);char buf[16384];size_t n=fread(buf,1,sizeof(buf)-1,f);fclose(f);buf[n]=0;
    assert(strstr(buf,"AEBracketedCaptureParams value=array:2"));
    const char *l=strstr(buf,"AEBracketedCaptureParams[0].SyntheticEV value=num:-1.5");
    const char *h=strstr(buf,"AEBracketedCaptureParams[1].SyntheticEV value=num:1.5");
    assert(l&&h&&l<h);
    assert(strstr(buf,"ProvidePreBracketedFrame value=bool:true"));
    assert(strstr(buf,"TestData data-prefix=abab")&&strstr(buf,"(truncated)"));
    unlink(logpath);unlink(armpath);
    puts("Native payload logging tests PASS");
    return 0;
}
